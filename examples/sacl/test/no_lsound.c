/* SPDX-License-Identifier: GPL-2.0-only
 * no_lsound.c - for test_player.c, which has no sound card: a libsound that
 * is not there. */
#include <errno.h>
#include <lsound.h>

lsound *lsound_open(const char *name, unsigned ins, unsigned outs, unsigned delay, lsound_process f, void *ud) { (void)name; (void)ins; (void)outs; (void)delay; (void)f; (void)ud; errno = ENOENT; return 0; }
void lsound_close(lsound *l) { (void)l; }
uint32_t lsound_id(const lsound *l) { (void)l; return 0; }
int lsound_lost(const lsound *l) { (void)l; return 1; }
int lsound_graph(struct audio_graph *g) { (void)g; errno = ENOENT; return -1; }
uint32_t lsound_find(const struct audio_graph *g, const char *name) { (void)g; (void)name; return 0; }
uint32_t lsound_card(const struct audio_graph *g) { (void)g; return 0; }
int lsound_link(uint32_t from, unsigned out, uint32_t to, unsigned in) { (void)from; (void)out; (void)to; (void)in; errno = ENOENT; return -1; }
int lsound_unlink(uint32_t from, unsigned out, uint32_t to, unsigned in) { return lsound_link(from, out, to, in); }
