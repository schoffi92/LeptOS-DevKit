#pragma once

/*
 * VirtualBox's guest device, VMMDev (PCI 80ee:cafe, class 08/80): how a
 * guest talks to VirtualBox for "the screen follows the window", mouse
 * integration and the like (Guest Additions' job on other systems).
 *
 * Numbers from Linux's vboxguest driver (drivers/virt/vboxguest/vmmdev.h,
 * include/uapi/linux/vbox_vmmdev_types.h) and VirtualBox's VMMDev.h.
 *
 *   BAR0  I/O ports: a request is sent by writing its physical address
 *         (32 bits, so below 4 GiB) to port + VMMDEV_PORT_REQUEST.
 *   BAR1  the VMMDev memory: VirtualBox sets have_events when an event
 *         is pending; the guest then asks for them (AcknowledgeEvents).
 *
 * A request is a header and a body in guest memory; VirtualBox reads it,
 * acts, and writes the result back (rc, and any OUT fields).
 */

#include <stdint.h>

#define VMMDEV_VENDOR           0x80EE
#define VMMDEV_DEVICE           0xCAFE
#define VMMDEV_PORT_REQUEST     0

/* The VMMDev memory (BAR1). */
struct vmmdev_memory {
    uint32_t size;
    uint32_t version;           /* VMMDEV_MEMORY_VERSION */
    uint8_t have_events;        /* an event is pending */
    uint8_t padding[3];
    uint32_t reserved;
};
#define VMMDEV_MEMORY_VERSION   1

struct vmmdev_header {
    uint32_t size;              /* of the whole request */
    uint32_t version;           /* VMMDEV_REQUEST_VERSION */
    uint32_t type;              /* VMMDEV_REQ_* */
    int32_t rc;                 /* OUT: VirtualBox's status, 0 = success */
    uint32_t reserved1;
    uint32_t requestor;
};
#define VMMDEV_REQUEST_VERSION  0x10001
#define VMMDEV_RC_PENDING       (-225)  /* VERR_INTERNAL_ERROR: preset, until VirtualBox answers */

enum {
    VMMDEV_REQ_GET_MOUSE_STATUS        = 1,
    VMMDEV_REQ_SET_MOUSE_STATUS        = 2,
    VMMDEV_REQ_ACKNOWLEDGE_EVENTS      = 41,
    VMMDEV_REQ_CTL_GUEST_FILTER_MASK   = 42,
    VMMDEV_REQ_REPORT_GUEST_INFO       = 50,
    VMMDEV_REQ_GET_DISPLAY_CHANGE_REQ2 = 54,
    VMMDEV_REQ_SET_GUEST_CAPABILITIES  = 56,
};

/* ReportGuestInfo: who we are. VirtualBox accepts little else before it. */
struct vmmdev_guest_info {
    struct vmmdev_header header;
    uint32_t interface_version; /* VMMDEV_VERSION */
    uint32_t os_type;
};
#define VMMDEV_VERSION          0x00010004
#define VMMDEV_OSTYPE_OTHER     0x00000  /* "unknown" in VirtualBox's list */
#define VMMDEV_OSTYPE_X64       0x00100

/* AcknowledgeEvents: the pending events (OUT), cleared by asking. */
struct vmmdev_events {
    struct vmmdev_header header;
    uint32_t events;
};

/* CtlGuestFilterMask (which events raise the interrupt) and
   SetGuestCapabilities (what the guest can do): bits to set and clear. */
struct vmmdev_mask {
    struct vmmdev_header header;
    uint32_t or_mask;
    uint32_t not_mask;
};

/* Events. */
#define VMMDEV_EVENT_MOUSE_CAPABILITIES_CHANGED (1u << 0)
#define VMMDEV_EVENT_DISPLAY_CHANGE_REQUEST     (1u << 2)
#define VMMDEV_EVENT_MOUSE_POSITION_CHANGED     (1u << 9)

/* Guest capabilities. */
#define VMMDEV_GUEST_SUPPORTS_GRAPHICS  (1u << 2)   /* it can follow display change requests */

/* GetMouseStatus / SetMouseStatus: mouse integration. The guest says it can
   take absolute positions; the host then reports where its mouse is over
   the VM's window, 0..VMMDEV_MOUSE_RANGE on each axis. Buttons still come
   from the PS/2 mouse. */
struct vmmdev_mouse_status {
    struct vmmdev_header header;
    uint32_t features;          /* VMMDEV_MOUSE_* */
    int32_t x, y;               /* OUT (get): 0..VMMDEV_MOUSE_RANGE */
};
#define VMMDEV_MOUSE_GUEST_CAN_ABSOLUTE  (1u << 0)
#define VMMDEV_MOUSE_HOST_WANTS_ABSOLUTE (1u << 1)  /* integration is on */
#define VMMDEV_MOUSE_NEW_PROTOCOL        (1u << 4)  /* positions come as events */
#define VMMDEV_MOUSE_RANGE               0xFFFF

/* GetDisplayChangeRequest2: the size the host would like (0 = no change). */
struct vmmdev_display_change2 {
    struct vmmdev_header header;
    uint32_t xres, yres, bpp;   /* OUT */
    uint32_t event_ack;         /* IN: 1 = this answers the event */
    uint32_t display;           /* OUT: which screen (0) */
};
