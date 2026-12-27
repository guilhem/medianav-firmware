/* SPDX-License-Identifier: MIT */
#pragma once
#include "micom.h"

/* Poll on the window thread. Never retain a handle to the producer's mapping. */
enum MicomResult micom_radio_read(RadioStation *out, int *flags);
