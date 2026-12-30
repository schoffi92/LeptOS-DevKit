/* SPDX-License-Identifier: GPL-2.0-only
 *
 * output.h - the output's settings (protect.h) in a file: one for the
 * computer's speakers, whatever board plays.
 */
#ifndef SACL_OUTPUT_H
#define SACL_OUTPUT_H

#include "protect.h"

/* What is not in the file, or no good, is as at first. */
void output_load(const char *path, struct sacl_output *);
/* 0, or why not. */
const char *output_save(const char *path, const struct sacl_output *);

#endif
