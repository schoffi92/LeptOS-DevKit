#pragma once
/*
 * rat/nic_ids.h - the Ethernet cards LeptOS has a driver for, by PCI ID.
 *
 * The kernel starts the driver of the first Ethernet card in this table
 * (rat_nic_find) and passes the device ID on; the driver looks its family
 * up here too. One table, so the two never disagree.
 *
 * The Realtek IDs are the PCIe RTL8111/8168 and RTL8101/8102 (not the
 * older PCI RTL8169, nor the 2.5 Gbit RTL8125, which differ).
 * The Intel IDs of the 82574 and the PCH parts (I217, I218, I219) are
 * those of Linux's e1000e driver (hw.h), as facts about the hardware.
 */

#include <stdint.h>

enum rat_nic_family {
    RAT_NIC_8254X = 1,          /* PRO/1000, 82540-82547: e1000d (VirtualBox's, QEMU's e1000) */
    RAT_NIC_82574,              /* 82574L/82583V, PCIe: e1000d (QEMU's e1000e) */
    RAT_NIC_PCH,                /* I217/I218/I219, in the chipset (PCH): e1000d */
    RAT_NIC_RTL8168,            /* Realtek RTL8111/8168/8101: rtl8168d */
};

struct rat_nic_id {
    uint16_t vendor, device;
    uint8_t family;             /* enum rat_nic_family */
    const char *name;
};

static const struct rat_nic_id RAT_NIC_IDS[] = {
    /* 8254x: the cards VirtualBox and QEMU offer */
    { 0x8086, 0x100E, RAT_NIC_8254X, "82540EM" },
    { 0x8086, 0x1004, RAT_NIC_8254X, "82543GC" },
    { 0x8086, 0x100F, RAT_NIC_8254X, "82545EM" },
    /* 82574 family */
    { 0x8086, 0x10D3, RAT_NIC_82574, "82574L" },
    { 0x8086, 0x10F6, RAT_NIC_82574, "82574LA" },
    { 0x8086, 0x150C, RAT_NIC_82574, "82583V" },
    /* PCH: I217, I218 */
    { 0x8086, 0x153A, RAT_NIC_PCH, "I217-LM" },
    { 0x8086, 0x153B, RAT_NIC_PCH, "I217-V" },
    { 0x8086, 0x155A, RAT_NIC_PCH, "I218-LM" },
    { 0x8086, 0x1559, RAT_NIC_PCH, "I218-V" },
    { 0x8086, 0x15A0, RAT_NIC_PCH, "I218-LM" },
    { 0x8086, 0x15A1, RAT_NIC_PCH, "I218-V" },
    { 0x8086, 0x15A2, RAT_NIC_PCH, "I218-LM" },
    { 0x8086, 0x15A3, RAT_NIC_PCH, "I218-V" },
    /* PCH: I219 (the number after LM/V is Intel's generation) */
    { 0x8086, 0x156F, RAT_NIC_PCH, "I219-LM" },
    { 0x8086, 0x1570, RAT_NIC_PCH, "I219-V" },
    { 0x8086, 0x15B7, RAT_NIC_PCH, "I219-LM2" },
    { 0x8086, 0x15B8, RAT_NIC_PCH, "I219-V2" },
    { 0x8086, 0x15B9, RAT_NIC_PCH, "I219-LM3" },
    { 0x8086, 0x15D7, RAT_NIC_PCH, "I219-LM4" },
    { 0x8086, 0x15D8, RAT_NIC_PCH, "I219-V4" },
    { 0x8086, 0x15E3, RAT_NIC_PCH, "I219-LM5" },
    { 0x8086, 0x15D6, RAT_NIC_PCH, "I219-V5" },
    { 0x8086, 0x15BD, RAT_NIC_PCH, "I219-LM6" },
    { 0x8086, 0x15BE, RAT_NIC_PCH, "I219-V6" },
    { 0x8086, 0x15BB, RAT_NIC_PCH, "I219-LM7" },
    { 0x8086, 0x15BC, RAT_NIC_PCH, "I219-V7" },
    { 0x8086, 0x15DF, RAT_NIC_PCH, "I219-LM8" },
    { 0x8086, 0x15E0, RAT_NIC_PCH, "I219-V8" },
    { 0x8086, 0x15E1, RAT_NIC_PCH, "I219-LM9" },
    { 0x8086, 0x15E2, RAT_NIC_PCH, "I219-V9" },
    { 0x8086, 0x0D4E, RAT_NIC_PCH, "I219-LM10" },
    { 0x8086, 0x0D4F, RAT_NIC_PCH, "I219-V10" },
    { 0x8086, 0x0D4C, RAT_NIC_PCH, "I219-LM11" },
    { 0x8086, 0x0D4D, RAT_NIC_PCH, "I219-V11" },
    { 0x8086, 0x0D53, RAT_NIC_PCH, "I219-LM12" },
    { 0x8086, 0x0D55, RAT_NIC_PCH, "I219-V12" },
    { 0x8086, 0x15FB, RAT_NIC_PCH, "I219-LM13" },
    { 0x8086, 0x15FC, RAT_NIC_PCH, "I219-V13" },
    { 0x8086, 0x15F9, RAT_NIC_PCH, "I219-LM14" },
    { 0x8086, 0x15FA, RAT_NIC_PCH, "I219-V14" },
    { 0x8086, 0x15F4, RAT_NIC_PCH, "I219-LM15" },
    { 0x8086, 0x15F5, RAT_NIC_PCH, "I219-V15" },
    { 0x8086, 0x1A1E, RAT_NIC_PCH, "I219-LM16" },
    { 0x8086, 0x1A1F, RAT_NIC_PCH, "I219-V16" },
    { 0x8086, 0x1A1C, RAT_NIC_PCH, "I219-LM17" },
    { 0x8086, 0x1A1D, RAT_NIC_PCH, "I219-V17" },
    { 0x8086, 0x550A, RAT_NIC_PCH, "I219-LM18" },
    { 0x8086, 0x550B, RAT_NIC_PCH, "I219-V18" },
    { 0x8086, 0x550C, RAT_NIC_PCH, "I219-LM19" },
    { 0x8086, 0x550D, RAT_NIC_PCH, "I219-V19" },
    { 0x8086, 0x550E, RAT_NIC_PCH, "I219-LM20" },
    { 0x8086, 0x550F, RAT_NIC_PCH, "I219-V20" },
    { 0x8086, 0x5510, RAT_NIC_PCH, "I219-LM21" },
    { 0x8086, 0x5511, RAT_NIC_PCH, "I219-V21" },
    { 0x8086, 0x0DC7, RAT_NIC_PCH, "I219-LM22" },
    { 0x8086, 0x0DC8, RAT_NIC_PCH, "I219-V22" },
    { 0x8086, 0x0DC5, RAT_NIC_PCH, "I219-LM23" },
    { 0x8086, 0x0DC6, RAT_NIC_PCH, "I219-V23" },
    { 0x8086, 0x57A0, RAT_NIC_PCH, "I219-LM24" },
    { 0x8086, 0x57A1, RAT_NIC_PCH, "I219-V24" },
    { 0x8086, 0x57B3, RAT_NIC_PCH, "I219-LM25" },
    { 0x8086, 0x57B4, RAT_NIC_PCH, "I219-V25" },
    { 0x8086, 0x57B7, RAT_NIC_PCH, "I219-LM27" },
    { 0x8086, 0x57B8, RAT_NIC_PCH, "I219-V27" },
    { 0x8086, 0x57B9, RAT_NIC_PCH, "I219-LM29" },
    { 0x8086, 0x57BA, RAT_NIC_PCH, "I219-V29" },
    /* Realtek: RTL8111/8168 (gigabit), RTL8101/8102 (Fast Ethernet) */
    { 0x10EC, 0x8168, RAT_NIC_RTL8168, "RTL8111/8168" },
    { 0x10EC, 0x8161, RAT_NIC_RTL8168, "RTL8111/8168" },
    { 0x10EC, 0x8136, RAT_NIC_RTL8168, "RTL8101/8102" },
};

/* The entry for vendor:device, or 0. */
static inline const struct rat_nic_id *rat_nic_find(uint16_t vendor, uint16_t device)
{
    for (unsigned i = 0; i < sizeof RAT_NIC_IDS / sizeof RAT_NIC_IDS[0]; i++)
        if (RAT_NIC_IDS[i].vendor == vendor && RAT_NIC_IDS[i].device == device)
            return &RAT_NIC_IDS[i];
    return 0;
}

/* The driver (boot module) for a family. */
static inline const char *rat_nic_driver(uint8_t family)
{
    return family == RAT_NIC_RTL8168 ? "rtl8168d" : "e1000d";
}

/* How the kernel passes the card to its driver: main(registers, this). */
#define RAT_NIC_ARG(irq, device)  ((uint64_t)(irq) | (uint64_t)(device) << 16)
#define RAT_NIC_ARG_IRQ(a)        ((uint8_t)(a))
#define RAT_NIC_ARG_DEVICE(a)     ((uint16_t)((a) >> 16))
