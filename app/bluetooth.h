/* SPDX-License-Identifier: MIT */
#pragma once

enum BlueStatus { BLUE_ABSENT, BLUE_STARTED, BLUE_WAITING, BLUE_TIMEOUT, BLUE_OFFLINE, BLUE_READY, BLUE_RECHECK };
enum BlueQuery { BLUE_STATUS = 0x01010d01, BLUE_COUNT = 0x01010702 };
enum BlueCall { BLUE_IDLE, BLUE_RINGING, BLUE_DIALING, BLUE_TALKING };
/* States from BLUE_OPENING on own the pairing panel. */
enum BlueVisibility { BLUE_HIDDEN, BLUE_PAIR_FAILED, BLUE_OPENING, BLUE_VISIBLE, BLUE_CLOSING, BLUE_ABORTING };
enum BlueCommand {
    BLUE_ANSWER, BLUE_REJECT, BLUE_HANGUP,
    BLUE_PREVIOUS, BLUE_NEXT, BLUE_TOGGLE
};

typedef struct {
    enum BlueStatus status;
    int paired, hands_free, remote; /* -1 until explicitly reported. */
    enum BlueCall call;
    int car_audio; /* Call audio: 1 car, 0 phone, -1 unreported. */
    enum BlueVisibility visibility;
    int pin; /* Set only while a pairing code is on offer. */
} Bluetooth;

void blue_reset(Bluetooth *bt, enum BlueStatus status);
int blue_event(Bluetooth *bt, unsigned event, unsigned value);
/* Returns the Blue.exe opcode and its scalar, or 0 when the state does not allow the command. */
unsigned blue_command(const Bluetooth *bt, enum BlueCommand command, unsigned *value);
