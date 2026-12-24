#pragma once

#include <stdint.h>

/*
 * Protocol of the set-user-ID helper (setidd, registered as "setid").
 *
 * The kernel reads no files, so it cannot see a file's set-user-ID bit.
 * A process about to run a file with S_ISUID or S_ISGID (exec, or
 * posix_spawn) asks this root service instead, with the file's absolute
 * path. The service opens the file itself and checks that
 *   - it is a regular file with a set-ID bit,
 *   - it is on the root volume (never a USB stick, a CD, /mnt or a pack:
 *     LeptOS's built-in "nosuid"),
 *   - the caller (its effective IDs, from the kernel) may execute it;
 * then copies it into shared memory, lets the caller map that read-only,
 * and tells the kernel (SYS_SETID_GRANT) that the caller's next exec or
 * spawn of exactly those bytes takes the file's owner as its effective
 * user ID (S_ISUID) and its group as its effective group ID (S_ISGID).
 * The caller cannot change a byte of the image, so it cannot run anything
 * else with those IDs.
 *
 * Request: the path (no terminator), FS_PATH_MAX at most.
 * Reply: struct setid_reply. RAT_EPERM: not a set-ID file on the root
 * volume -- run it as an ordinary program. RAT_EACCES: the caller may not
 * execute it. Other RAT_E*: the file could not be read.
 */

#define SETID_SERVICE "setid"

struct setid_reply {
    int64_t status;
    uint64_t shm;                   /* the image's shared memory object */
    uint64_t size;                  /* the file's size */
};
