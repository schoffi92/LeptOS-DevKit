#pragma once

/*
 * ~/.config/gamepads: the user's game controller settings, one block for
 * each model of pad (its USB ids), as the Game controllers panel (padset)
 * writes them:
 *
 *      # Game controllers (written by the Game controllers settings).
 *      pad=045e:0b12
 *      deadzone=10,8                      left stick, right stick: per cent
 *      cal=0,-32100,250,32300             axis, min, centre, max
 *      cal=1,-31800,-120,32000
 *      map=a:b1,b:b0,...                  a padmap string (lib/padmap.h)
 *
 * The desktop reads it at login and hands it to inputd (padcfg_push), which
 * applies it to every pad (rat/pad.h, PAD_CONFIG); the panel writes it and
 * pushes it at once. Like lib/inputcfg.c it uses no libc, so native
 * programs and POSIX ones can both link it.
 */
#include <stdint.h>
#include <rat/pad.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PADCFG_MAX PADS_MAX

struct padcfg_set {
    int n;
    struct pad_config pad[PADCFG_MAX];
};

/* A model's settings with nothing set: its own ways. */
void padcfg_defaults(struct pad_config *c, uint16_t vendor, uint16_t product);

/* Nothing set (no dead zone, calibration or mapping)? */
int padcfg_empty(const struct pad_config *c);

/* The settings for a model; with create, new defaults when there are none
   (NULL when the set is full). */
struct pad_config *padcfg_find(struct padcfg_set *s, uint16_t vendor, uint16_t product,
                               int create);

/* An empty set, then whatever `path` holds. 0, or a negative RAT_E* when
   it could not be read (s is then empty). */
int padcfg_load(const char *path, struct padcfg_set *s);

/* Write s to path (the directory must exist); models with nothing set are
   left out. 0, or a negative RAT_E*. */
int padcfg_save(const char *path, const struct padcfg_set *s);

/* Hand s to inputd: its old settings are dropped, these apply at once.
   0, or a negative RAT_E* (RAT_EPERM: not the user at the screen). */
int64_t padcfg_push(const struct padcfg_set *s);

/* Hand one model's settings to inputd (the panel, as they change). */
int64_t padcfg_push_one(const struct pad_config *c);

#ifdef __cplusplus
}
#endif
