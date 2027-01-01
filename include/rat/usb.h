#pragma once

#include <stdint.h>
#include <rat/block.h>

/*
 * Protocol of xhcid ("usb") for USB storage: sticks, disks, card readers.
 *
 * xhcid talks to the device (Bulk-Only Transport, SCSI commands) and keeps
 * a table of storage units: one per logical unit (LUN) of a device, so a
 * card reader with four slots has four. A unit is not a block device by
 * itself: a block request carries no device id, so each name needs a
 * process of its own. usbstor (src/user/programs/usbstor) watches the
 * table and starts, for each unit, a child that registers "usb0",
 * "usb1"... and passes its block requests on here with the unit's number.
 * A CD or DVD drive is "cd4".."cd7" instead (cd0-cd3 are satacd's SATA
 * drives): a disc, read-only, with no partition table to look for.
 *
 * Discs come and go in a drive that stays: xhcid asks each CD/DVD unit
 * every two seconds (TEST UNIT READY) and counts a change in `medium`
 * (taken out, put in, swapped: the generation goes up too). A disc put in
 * after USB_EJECT makes the unit usable again (`ejected` back to 0).
 *
 * Only root may ask, except USB_LIST.
 */

#define USB_UNITS 8

enum usb_op {
    USB_LIST  = 1,  /* the table now */
    USB_WATCH = 2,  /* the table, once it differs from generation `gen`:
                       the reply waits until a unit comes or goes */
    USB_IO    = 3,  /* a block request for unit `unit` (whose id is `id`):
                       a struct block_request (and data) follows; the reply
                       is a block_reply (and data), as from any block driver */
    USB_EJECT = 4,  /* unit `unit` (whose id is `id`): the device writes out
                       its cache (SYNCHRONIZE CACHE) and stops, a drive
                       opens its tray (START STOP UNIT, LoEj). The unit
                       stays in the table as `ejected` until it is pulled
                       out; USB_IO on it is RAT_ENOENT. The reply is a
                       block_reply: status 0 (also when the device does
                       not know one of the commands), RAT_ENOENT, or
                       RAT_EIO: the cache could not be written, and the
                       unit is not ejected */
    USB_SYNC  = 5,  /* every disk writes out its cache now (powerd, before
                       the computer goes off). A block_reply: status 0, or
                       RAT_EIO if one could not */
};

struct usb_request {
    uint32_t op;
    uint32_t unit;          /* USB_IO: index in the table */
    uint32_t id;            /* USB_IO: the unit's id; RAT_ENOENT if it is gone */
    uint32_t gen;           /* USB_WATCH: the generation the caller has */
    /* USB_IO: struct block_request, then for BLOCK_WRITE its data */
};

/*
 * The usbstor service ("usbstor"): it gives units their block devices,
 * mounts what is on them (disks automount), and ejects on behalf of the
 * user at the screen, who is not root (USBSTOR_EJECT: runs disks eject;
 * root or the session's user only, RAT_EPERM otherwise). The reply is an
 * int64_t status: 0, RAT_EBUSY (files are open on it), RAT_ENOENT (no
 * such USB disk), RAT_EIO (it did not eject).
 */
#define USBSTOR_NAME "usbstor"
#define USBSTOR_EJECT 1

struct usbstor_request {
    uint32_t op;            /* USBSTOR_EJECT */
    char disk[16];          /* "usb0", "cd4" */
};

/* Messages. Its watcher child tells the service that the table changed;
   disks automount tells the desktop where a volume was mounted (data:
   the mount point, 0-terminated). */
#define USBSTOR_MSG_CHANGED 0x75736263u     /* "usbc" */
#define USB_MSG_MOUNTED     0x7573626Du     /* "usbm" */

/* SCSI peripheral types (INQUIRY): what the unit is. */
#define USB_TYPE_DISK   0x00
#define USB_TYPE_CDROM  0x05

/* USB CD/DVD drives' block devices: cd<USB_CD_FIRST>.. (USB_CDS of them). */
#define USB_CD_FIRST 4
#define USB_CDS      4

struct usb_unit {
    uint32_t present;       /* 0: an empty entry */
    uint32_t id;            /* new for every unit that comes, and for every
                               card put in a reader: never reused */
    uint64_t blocks;        /* the size in BLOCK_SIZE blocks (0: no medium) */
    uint32_t sector;        /* the device's own sector size: 512, 2048, 4096 */
    uint8_t type;           /* USB_TYPE_* */
    uint8_t removable;      /* removable medium (INQUIRY RMB): cards, discs */
    uint8_t lun;
    uint8_t ejected;        /* USB_EJECT: no more I/O; pull it out (or replug) */
    char vendor[12];        /* INQUIRY, spaces trimmed */
    char product[20];
    char where[24];         /* "port 5", "port 5.2": the USB port it is on */
    uint32_t medium;        /* goes up when the medium changes (CD/DVD units) */
    uint32_t reserved;
};

struct usb_list_reply {
    int64_t status;
    uint32_t gen;           /* goes up whenever a unit comes or goes */
    uint32_t count;         /* USB_UNITS */
    struct usb_unit units[USB_UNITS];
};
