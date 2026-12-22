#pragma once

/*
 * ahcid's control name, "ahci": its CD and DVD drives (ATAPI), for satacd.
 *
 * A registered name is one process, and ahcid is one process for the whole
 * controller: its disk is "sata0" (block protocol, as ever), and its drives
 * are reached through this name instead. satacd, a service, gives each
 * drive its block device, "cd0", "cd1", by forwarding block requests here
 * (as usbstor does for xhcid's units).
 *
 * Every request starts with struct ahci_request. AHCI_LIST is anyone's;
 * the rest are root's (satacd runs as root and checks its own callers).
 *
 *   AHCI_LIST   -> struct ahci_list_reply: the drives
 *   AHCI_IO     drive `drive`: a struct block_request (and data) follows;
 *               the reply is a block_reply (and data) in 512-byte blocks,
 *               as from any block driver. BLOCK_INFO asks the drive whether
 *               a disc is in (block_count 0: none). Writes: RAT_EROFS.
 *   AHCI_EJECT  drive `drive`: open the tray (START STOP UNIT, LoEj);
 *               status in a block_reply
 *
 * A drive's `medium` counts the discs it has seen: it changes when one is
 * taken out or put in, and satacd then ends the drive's block device and
 * starts it anew, so that a filesystem served from the old disc ends with
 * it (they watch their device) and the new one is mounted.
 */

#include <stdint.h>

#define AHCI_NAME   "ahci"
#define AHCI_DRIVES 4

/* Both names reach the same process, so these never equal a block op
   (1-6): "AH" in the high half. */
enum ahci_op {
    AHCI_LIST  = 0x41480001,
    AHCI_IO    = 0x41480002,
    AHCI_EJECT = 0x41480003,
};

struct ahci_request {
    uint32_t op;
    uint32_t drive;
};

struct ahci_drive {
    uint8_t present;
    uint8_t port;
    uint8_t pad[2];
    uint32_t medium;        /* changes with every disc out or in */
    uint64_t blocks;        /* 512-byte blocks on the disc in it; 0: none */
    char model[41];
    uint8_t pad2[7];
};

struct ahci_list_reply {
    int64_t status;
    struct ahci_drive drives[AHCI_DRIVES];
};

/*
 * satacd's own name, "satacd": it ejects a disc for the user at the screen,
 * who is not root (as usbstor does for a stick). The request is a struct
 * usbstor_request (rat/usb.h) with op USBSTOR_EJECT and disk "cd0"; the
 * reply an int64_t status.
 */
#define SATACD_NAME "satacd"
