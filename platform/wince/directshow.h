/* SPDX-License-Identifier: MIT */
/* One audio file at a time through the filters of the CE image.
   Results are LocalError values. Nothing calls back into the program. */
#pragma once
#include "local_types.h"
#include <stddef.h>

/* Loads a file, not yet running. Give it only files that format_check accepts:
   the graph would also render video. */
int directshow_open(const wchar_t *path, unsigned *duration_ms);
int directshow_run(void);
int directshow_pause(void);
/* Call only while running. Sets finished at the end of the file. */
int directshow_poll(unsigned *elapsed_ms, int *finished);
/* Stops and releases everything. Safe when nothing is open. */
void directshow_close(void);
