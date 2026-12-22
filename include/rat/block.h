#pragma once

#include <stdint.h>

/*
 * Protocol of block device drivers (the virtual drive registers as
 * "drive"). Clients use call(): the request is a block_request, followed
 * for BLOCK_WRITE by the data; the reply is a block_reply, followed for
 * BLOCK_READ by the data.
 */

#define BLOCK_SIZE 512
#define BLOCK_MAX_PER_REQUEST 8         /* 4 KiB per call */

enum block_op {
    BLOCK_INFO  = 1,    /* how big is the device? */
    BLOCK_READ  = 2,    /* read `count` blocks starting at `first` */
    BLOCK_WRITE = 3,    /* write `count` blocks starting at `first` */
    BLOCK_CLAIM = 4,    /* become the device's only writer (see below) */
    BLOCK_RELEASE = 5,  /* stop being it (the claim's owner only) */
    BLOCK_EJECT = 6,    /* a removable device: write out its cache, stop,
                           open a tray; then the device goes (see below) */
    BLOCK_SCSI  = 7,    /* a CD/DVD drive: one SCSI (MMC) command (below) */
};

/*
 * BLOCK_CLAIM: the first process to claim a device is its only writer
 * until it ends: BLOCK_WRITE from anyone else gets RAT_EBUSY, and so does
 * a second claim. Reading stays open to all. A filesystem server claims
 * the device it serves, and a checker claims the device it repairs, so a
 * repair cannot run under a live server (docs/fsck.md). diskpart keeps
 * claims for its partitions, ahcid for its whole disk (the installer
 * claims it while it lays the disk out); a driver that does not answers
 * RAT_EINVAL, and its device stays open to every writer.
 *
 * BLOCK_RELEASE: the owner gives the claim up before it ends (the
 * installer, once the disk is laid out, to fill a partition through
 * diskpart). From anyone else: RAT_EPERM; with no claim: nothing to do, 0.
 */

/*
 * BLOCK_EJECT (root, as every request but BLOCK_INFO): a USB stick or
 * drive (usbstor) asks the device to write out its cache and stop, then
 * the block device ends -- its partitions with it -- and the unit stays
 * ejected until it is pulled out. RAT_EBUSY while another process holds
 * the claim (a filesystem still mounted: disks eject unmounts first);
 * a device that cannot eject answers RAT_EINVAL.
 */

/*
 * BLOCK_SCSI (root; RAT_EBUSY while another process holds the claim,
 * unless the command only asks -- block_scsi_asks below): one
 * SCSI command, as the drive's own (MMC) command set has it, passed to a
 * CD/DVD drive as it is -- what burn needs to write a disc: GET
 * CONFIGURATION, READ DISC INFORMATION, MODE SELECT, WRITE(10), CLOSE
 * TRACK/SESSION, BLANK... cd0-cd3 (satacd -> ahcid, an ATAPI PACKET) and
 * cd4-cd7 (usbstor -> xhcid, bulk-only transport) answer it; other devices
 * answer RAT_EINVAL.
 *
 * The request is a block_request (count and first unused), then a
 * block_scsi, then for BLOCK_SCSI_OUT its `len` bytes. The reply is a
 * block_reply (status: 0 if the command reached the drive and an answer
 * came back, whatever it was; RAT_EIO if the transport broke), then a
 * block_scsi_result, then for BLOCK_SCSI_IN the bytes that came.
 *
 * While commands come (and for 15 s after the last) the driver leaves the
 * drive alone: no "is a disc in?" polling, whose answers during a burn
 * ("long write in progress") would look like a disc taken out.
 */
#define BLOCK_SCSI_DATA_MAX 8192        /* 4 disc sectors per command */
enum { BLOCK_SCSI_NONE = 0, BLOCK_SCSI_IN = 1, BLOCK_SCSI_OUT = 2 };

struct block_scsi {
    uint8_t cdb[16];
    uint8_t cdb_len;        /* 6, 10 or 12 (an ATAPI drive takes 12) */
    uint8_t dir;            /* BLOCK_SCSI_NONE, _IN, _OUT */
    uint16_t reserved;
    uint32_t len;           /* data bytes: wanted (IN) or following (OUT) */
    uint32_t reserved2;
};

struct block_scsi_result {
    uint8_t status;         /* 0 good, 2 check condition (sense below) */
    uint8_t key, asc, ascq; /* the sense: key 2 not ready, 3 medium error,
                               5 illegal request, 6 unit attention... */
    uint32_t len;           /* bytes that came back (IN) */
};

/* Commands that only ask the drive (what it is, what disc is in, where
   its tracks are): allowed under another's claim, so burn info works on a
   mounted disc. Every other command (writing, blanking, the tray...)
   waits until no one holds it. */
static inline int block_scsi_asks(uint8_t opcode)
{
    switch (opcode) {
    case 0x00:              /* TEST UNIT READY */
    case 0x03:              /* REQUEST SENSE */
    case 0x12:              /* INQUIRY */
    case 0x25:              /* READ CAPACITY */
    case 0x43:              /* READ TOC/PMA/ATIP */
    case 0x46:              /* GET CONFIGURATION */
    case 0x4A:              /* GET EVENT STATUS NOTIFICATION (polled) */
    case 0x51:              /* READ DISC INFORMATION */
    case 0x52:              /* READ TRACK INFORMATION */
    case 0x5A:              /* MODE SENSE(10) */
    case 0x5C:              /* READ BUFFER CAPACITY */
    case 0xAC:              /* GET PERFORMANCE */
    case 0xBD:              /* MECHANISM STATUS */
        return 1;
    default:
        return 0;
    }
}

/* The most a BLOCK_SCSI request or reply takes. */
#define BLOCK_SCSI_CALL_MAX (sizeof(struct block_request) + sizeof(struct block_scsi) + \
                             BLOCK_SCSI_DATA_MAX)
#define BLOCK_SCSI_REPLY_MAX (sizeof(struct block_reply) + sizeof(struct block_scsi_result) + \
                              BLOCK_SCSI_DATA_MAX)

struct block_request {
    uint32_t op;
    uint32_t count;
    uint64_t first;
    /* BLOCK_WRITE: count * BLOCK_SIZE bytes of data follow */
};

struct block_reply {
    int64_t status;         /* 0, or a negative RAT_E* code */
    uint64_t block_count;   /* size of the device, in blocks */
    /* BLOCK_READ: count * BLOCK_SIZE bytes of data follow */
};

/*
 * Who may ask. A disk's sectors hold every file on it, whatever the files'
 * own permissions say (/etc/shadow too), so only root reads, writes and
 * claims a block device: the filesystem servers, checkers and formatters,
 * the installer, disks. BLOCK_INFO, the size, is anyone's. A driver
 * accepts with the caller's uid (sys_accept_cred) and answers RAT_EPERM
 * where this says so.
 */
static inline int block_refused(uint32_t uid, const void *request, uint64_t len)
{
    const struct block_request *rq = (const struct block_request *)request;
    return uid != 0 /* RAT_ROOT_UID */ && !(len >= sizeof *rq && rq->op == BLOCK_INFO);
}
