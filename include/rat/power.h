#pragma once

#include <stdint.h>

/*
 * powerd: the service that reboots or shuts down the machine for programs that
 * are not root. The kernel's SYS_POWER is root only; powerd runs as root, is
 * registered as "powerd", and brings the machine down for a caller it trusts
 * (root, or a member of the wheel group). See programs/powerd.
 *
 * The request op is one of the RAT_POWER_* actions from <rat/abi.h>. On an
 * authorized request the machine goes down, so the reply is only ever seen when
 * the request was refused (status < 0) or the hardware would not obey.
 */

#define POWERD_NAME "powerd"

struct powerd_request {
    uint32_t op;                /* RAT_POWER_REBOOT or RAT_POWER_OFF */
};

struct powerd_reply {
    int32_t status;             /* 0 accepted, else a negative RAT_E* code */
};
