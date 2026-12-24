#pragma once

#include <stdint.h>

/*
 * SYS_HWINFO (root only): what the kernel knows of the machine, raw, for
 * hwreport to put in its report. hwinfo(kind, index, buffer, length)
 * copies up to length bytes of item `index` and returns its whole size;
 * RAT_ENOENT past the last.
 */
#define RAT_HW_BOOT   0     /* index 0: struct rat_hw_boot */
#define RAT_HW_MEMMAP 1     /* index i: struct rat_hw_mem, the firmware's map, entry i */
#define RAT_HW_PCI    2     /* index i: struct rat_hw_pci, PCI function i (bridges too) */
#define RAT_HW_ACPI   3     /* index i: ACPI table i, as the firmware wrote it */

#define RAT_HW_BIOS 0
#define RAT_HW_UEFI 1

struct rat_hw_boot {
    uint32_t firmware;              /* RAT_HW_BIOS, RAT_HW_UEFI */
    int32_t acpi_revision;          /* the RSDP's (0: ACPI 1.0); -1: no ACPI */
    char acpi_oem[8];               /* the RSDP's OEM id */
    uint64_t kernel_phys;           /* where the boot loader put the kernel */
    uint64_t usable_bytes;          /* RAM the kernel may use */
    uint64_t high_bytes;            /* ... of it above 4 GiB */
    uint64_t crash_record[2];       /* where a panic's record goes (0: nowhere) */
    uint32_t fb_width, fb_height, fb_pitch, tick_hz;
    uint64_t clock_rate;            /* Hz */
    char clock[24];                 /* HPET, ACPI PM timer, counted ticks */
    char tick[24];                  /* local APIC timer, PIT */
    char measured[40];              /* what the tick was measured on */
    char bootloader[64];
    char cmdline[256];
};

struct rat_hw_mem {
    uint64_t start, length;
    uint32_t type;                  /* 1 usable, 2 reserved, 3 ACPI, 4 ACPI NVS, 5 bad */
    uint32_t pad;
};

struct rat_hw_pci {
    uint8_t bus, dev, fn, pad[5];
    uint32_t config[64];            /* its first 256 bytes of configuration space */
};
