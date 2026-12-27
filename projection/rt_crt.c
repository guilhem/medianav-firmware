/* SPDX-License-Identifier: MIT */
/* The C library functions the receiver needs that the CE imports here do not provide. */
#include <string.h>
#include <time.h>

typedef struct {
    unsigned short year, month, weekday, day, hour, minute, second, ms;
} system_time;
__declspec(dllimport) void GetSystemTime(system_time *);

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        ++a, ++b;
    return (unsigned char)*a - (unsigned char)*b;
}

char *strcpy(char *to, const char *from)
{
    for (char *p = to; (*p++ = *from++);)
        ;
    return to;
}

/* UTC seconds since 1970 from the unit's clock. 32-bit arithmetic avoids 64-bit division helpers. */
time_t time(time_t *out)
{
    system_time t;
    GetSystemTime(&t);
    time_t now = (time_t)-1;
    if (t.year >= 1970 && t.year < 2100 && t.month >= 1 && t.month <= 12) {
        static const unsigned short before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
        unsigned days = (t.year - 1970u) * 365u + (t.year - 1969u) / 4u + before[t.month - 1] + t.day - 1u;
        if (t.month > 2 && t.year % 4 == 0)
            ++days;
        now = (time_t)days * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
    }
    if (out)
        *out = now;
    return now;
}
