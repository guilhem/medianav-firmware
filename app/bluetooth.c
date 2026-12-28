/* SPDX-License-Identifier: MIT */
#include "bluetooth.h"

void blue_reset(Bluetooth *bt, enum BlueStatus status)
{
    *bt = (Bluetooth){.status = status, .paired = -1, .hands_free = -1, .remote = -1, .car_audio = -1};
}

/* Opcodes and scalars as sent by the original 9.1.3 AppMain to the BLUE window. */
unsigned blue_command(const Bluetooth *bt, enum BlueCommand command, unsigned *value)
{
    int ringing = bt->call == BLUE_RINGING, talking = bt->call == BLUE_TALKING;
    int media = bt->remote == 1 && bt->call == BLUE_IDLE;
    int allowed = 0;
    unsigned opcode = 0;
    *value = 0;
    switch (command) {
    case BLUE_ANSWER: opcode = 0x01040301; allowed = ringing; break;
    case BLUE_REJECT: opcode = 0x01040401; allowed = ringing; break;
    case BLUE_HANGUP: opcode = 0x01040c01; allowed = talking || bt->call == BLUE_DIALING; break;
    case BLUE_PREVIOUS: opcode = 0x01070401; allowed = media; break;
    case BLUE_NEXT: opcode = 0x01070301; allowed = media; break;
    case BLUE_TOGGLE: opcode = 0x01070201; allowed = media; break;
    }
    return allowed && (bt->status == BLUE_READY || bt->status == BLUE_RECHECK) ? opcode : 0;
}

/* Scalar events only. No address, phone number or contact data enters AppMain. */
int blue_event(Bluetooth *bt, unsigned event, unsigned value)
{
    unsigned low = value & 0xffff;
    if (event == 0x04010d01 && low <= 1 &&
        (bt->status == BLUE_WAITING || bt->status == BLUE_RECHECK)) {
        if (low)
            bt->status = BLUE_READY;
        else
            blue_reset(bt, BLUE_OFFLINE);
        return 1;
    }
    /* Accepted in any status: a disable must be confirmed even after readiness is lost. */
    if (event == 0x04010901) { /* low 1 means success, for enable and disable alike. */
        if (low == 1 && bt->visibility == BLUE_OPENING)
            bt->visibility = BLUE_VISIBLE;
        else if (low == 0 && bt->visibility == BLUE_OPENING)
            bt->visibility = BLUE_ABORTING;
        else if (low == 1 && bt->visibility == BLUE_ABORTING)
            bt->visibility = BLUE_PAIR_FAILED;
        else if (low == 1 && bt->visibility == BLUE_CLOSING)
            bt->visibility = BLUE_HIDDEN;
        else
            return 0;
        return 1;
    }
    if (bt->status != BLUE_READY && bt->status != BLUE_RECHECK)
        return 0;
    switch (event) {
    case 0x04010702:
        if (low > 255)
            return 0;
        bt->paired = (int)low;
        break;
    case 0x03040101: /* Connect results: low 0 is success, 1 is failure. */
        if (low)
            return 0;
        bt->hands_free = 1;
        break;
    case 0x03070101:
        if (low)
            return 0;
        bt->remote = 1;
        break;
    case 0x03070201: bt->remote = 0; break;
    case 0x03010806:
        bt->remote = 0;
        /* Fall through */
    case 0x03040701:
        bt->hands_free = 0;
        bt->call = BLUE_IDLE;
        bt->car_audio = -1;
        break;
    case 0x03040201: bt->call = BLUE_RINGING; break;
    case 0x03041201: bt->call = BLUE_DIALING; break;
    case 0x03041301: bt->call = BLUE_TALKING; break;
    case 0x03040401: /* Rejected. */
    case 0x03040c01: /* Single-call indication only. */
        bt->call = BLUE_IDLE;
        bt->car_audio = -1;
        break;
    case 0x03041401:
        if (low > 1)
            return 0;
        bt->car_audio = (int)low;
        break;
    default: return 0;
    }
    return 1;
}
