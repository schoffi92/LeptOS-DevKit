#pragma once

/*
 * <spawn.h>: newlib's, plus POSIX_SPAWN_SETSID (POSIX 2024; glibc's
 * value): the child leads a new session and process group.
 */

#include_next <spawn.h>

#ifndef POSIX_SPAWN_SETSID
#define POSIX_SPAWN_SETSID 0x80
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* glibc 2.35's: the child's group takes the terminal tcfd (one of the
   caller's descriptors here) before the child runs. */
int posix_spawn_file_actions_addtcsetpgrp_np(posix_spawn_file_actions_t *, int tcfd);

/* LeptOS's: the child acts for uid/gid; only root may ask. */
int posix_spawnattr_setuser_np(posix_spawnattr_t *, uid_t uid, gid_t gid);

#ifdef __cplusplus
}
#endif
