/* SPDX-License-Identifier: LGPL-2.1-only
 *
 * pack.h - reads .saclpedal and .saclfx files, which are ZIP files.
 */
#ifndef SACL_PACK_H
#define SACL_PACK_H

#include <stddef.h>

struct pack { unsigned char *data; size_t size, list; unsigned count; };

/* 0, or why not. */
const char *pack_open(struct pack *p, const char *path);
/* From memory that the pack takes over, and frees, whatever happens. */
const char *pack_from(struct pack *p, unsigned char *data, size_t size);
void pack_close(struct pack *p);

/* What is in it under this name, checked against its CRC, with a zero after
   the end. free() it. 0 if there is none or it is damaged. */
unsigned char *pack_get(const struct pack *p, const char *name, size_t *size);

/* A whole file, for others too. *why is set if it gives 0. */
unsigned char *file_read(const char *path, size_t most, size_t *size, const char **why);

#endif
