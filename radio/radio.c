/* SPDX-License-Identifier: MIT */
#include "radio.h"

/* European frequency plan for Media Nav Evolution 9.1.3. */
int radio_valid(int band, unsigned khz)
{
    if (band == 0)
        return khz >= 87500 && khz <= 108000 && khz % 50 == 0;
    return band == 1 && ((khz >= 149 && khz <= 283) || (khz >= 522 && khz <= 1611));
}

void radio_frequency(char label[RADIO_LABEL], unsigned khz, char decimal)
{
    char *p = label;
    if (radio_valid(1, khz)) {
        if (khz >= 1000)
            *p++ = '1';
        *p++ = '0' + khz / 100 % 10;
        *p++ = '0' + khz / 10 % 10;
        *p++ = '0' + khz % 10;
        *p++ = ' ';
        *p++ = 'k';
        *p++ = 'H';
        *p++ = 'z';
        *p = 0;
        return;
    }
    *p++ = 'F';
    *p++ = 'M';
    *p++ = ' ';
    if (khz >= 100000)
        *p++ = '1';
    *p++ = '0' + khz / 10000 % 10;
    *p++ = '0' + khz / 1000 % 10;
    *p++ = decimal;
    *p++ = '0' + khz / 100 % 10;
    if (khz % 100)
        *p++ = '0' + khz / 10 % 10;
    *p = 0;
}
