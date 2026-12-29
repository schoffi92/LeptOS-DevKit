#pragma once

#include <stdint.h>

/*
 * virtd: who may have a virtual machine, and how large
 * (docs/virtual-machines.md). A program calls it (sys_lookup, sys_call)
 * before RAT_HVM_CREATE. If its user is a member of the group `virt`,
 * virtd allows that process one guest (RAT_HVM_GRANT), with at most the
 * memory /etc/virt.conf says. Both files are read at every request.
 */

#define VIRTD_NAME "virtd"
#define VIRT_GROUP "virt"

#define VIRTD_ASK 1

struct virtd_request {
    uint32_t op;                /* VIRTD_ASK */
};

struct virtd_reply {
    int32_t status;             /* 0; RAT_EPERM: not in the group; or another RAT_E* */
    uint32_t reserved;
    uint64_t guest_max;         /* the most memory the guest may have, bytes */
};
