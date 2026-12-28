/* SPDX-License-Identifier: MIT */
#pragma once

/* Called only on the dashboard window thread. */
int bluetooth_poll(int listener, int refresh);
int bluetooth_receive(unsigned event, unsigned value);
void bluetooth_pair(int on);
void bluetooth_command(int command); /* enum BlueCommand; ignored when the state forbids it. */
