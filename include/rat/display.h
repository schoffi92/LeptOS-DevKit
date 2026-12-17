#pragma once

#include <stdint.h>

/*
 * How the kernel starts the display server.
 *
 * The kernel gives the display server two things:
 *   - the framebuffer GRUB set up (through VBE or GOP), mapped read/write at
 *     DISPLAY_FB_ADDRESS. The pixel format is always XRGB: 32 bits, blue in
 *     the low byte, then green, then red; the kernel hands over only
 *     framebuffers like that.
 *   - the graphics card, if it found one (PCI class 03, VGA-compatible):
 *     its memory BARs mapped at DISPLAY_BAR_ADDRESS(i), and its I/O BARs'
 *     ports opened, so a backend can drive the card itself (the display
 *     server's gpu.h: VMware SVGA II, later Intel HD Graphics).
 *
 * All of it is described by one read-only page at DISPLAY_BOOT_ADDRESS,
 * struct display_boot. The display server starts as
 *   main(DISPLAY_BOOT_ADDRESS, DISPLAY_BOOT_VERSION).
 */

#define DISPLAY_BOOT_ADDRESS ((uint64_t)0x4FFFF000)
#define DISPLAY_BOOT_VERSION 1
#define DISPLAY_FB_ADDRESS   ((uint64_t)0x50000000)

/* The card's memory BARs, each in a slot of its own 1 GiB (a bigger BAR is
   mapped only up to that). Prefetchable BARs (video memory) are mapped
   cacheable, the others (registers) cache-disabled. */
#define DISPLAY_BAR_ADDRESS(i) ((uint64_t)0x100000000 + (uint64_t)(i) * 0x40000000)
#define DISPLAY_BAR_MAX        ((uint64_t)0x40000000)

enum display_bar_kind {
    DISPLAY_BAR_NONE = 0,
    DISPLAY_BAR_IO,             /* ports first .. first + size - 1, opened */
    DISPLAY_BAR_MEM,            /* mapped at addr, size bytes */
};

struct display_bar {
    uint8_t  kind;              /* enum display_bar_kind */
    uint8_t  prefetch;          /* video memory (mapped cacheable) */
    uint8_t  pad[6];
    uint64_t phys;              /* physical address, or the first port */
    uint64_t size;              /* bytes (or ports) the card decodes */
    uint64_t addr;              /* where it is mapped here (memory); 0 = not mapped */
};

struct display_boot {
    uint32_t version;           /* DISPLAY_BOOT_VERSION */
    uint32_t fb_width, fb_height, fb_pitch;   /* pitch in bytes */
    uint64_t fb_phys;
    uint64_t fb_addr;           /* DISPLAY_FB_ADDRESS */

    /* The graphics card; vendor 0 = none found (the framebuffer only). */
    uint16_t pci_vendor, pci_device;
    uint8_t  pci_bus, pci_dev, pci_fn;
    uint8_t  pci_irq;           /* 0xFF = none */
    uint8_t  pci_class, pci_subclass, pci_prog_if;
    uint8_t  pad[5];
    struct display_bar bar[6];
};
