#pragma once

/*
 * Intel integrated graphics, display version 12 and 13 (Gen12, "Xe"):
 * Tiger Lake, Rocket Lake, Alder Lake, Raptor Lake. The display engine's
 * registers, at their byte offset in BAR0 (GTTMMADR: 16 MiB, the registers
 * in the first half and the global GTT from 8 MiB).
 *
 * Every number here was checked against the Linux i915 driver's register
 * headers (drivers/gpu/drm/i915: display/intel_display_regs.h,
 * display/intel_display_device.c, display/skl_universal_plane_regs.h,
 * display/intel_cursor_regs.h, display/intel_gmbus_regs.h, gt/intel_gtt.h,
 * include/drm/intel/pciids.h), except where a comment says "unverified".
 *
 * Per-pipe and per-transcoder registers repeat every 0x1000 bytes from
 * pipe/transcoder A (i915's _PICK_EVEN, and its offset tables for these
 * platforms: pipes 0x70000.. 0x73000, transcoders 0x60000.. 0x63000).
 */

#include <stdint.h>

#define INTEL_PCI_VENDOR        0x8086
#define INTEL_PIPE_STEP         0x1000
#define INTEL_PIPES             4       /* A..D (Rocket Lake has A..C) */

/* Transcoder: the timing generator. TRANSCONF sits in the pipe's block. */
#define INTEL_TRANSCONF(t)      (0x70008 + (t) * INTEL_PIPE_STEP)
#define   TRANSCONF_ENABLE      (1u << 31)      /* asked for */
#define   TRANSCONF_STATE       (1u << 30)      /* actually running */
#define INTEL_TRANS_HTOTAL(t)   (0x60000 + (t) * INTEL_PIPE_STEP)  /* total-1 << 16 | active-1 */
#define INTEL_TRANS_VTOTAL(t)   (0x6000C + (t) * INTEL_PIPE_STEP)
#define INTEL_PIPESRC(p)        (0x6001C + (p) * INTEL_PIPE_STEP)  /* width-1 << 16 | height-1 */

/* Universal plane 1, the pipe's primary plane. */
#define INTEL_PLANE_CTL(p)      (0x70180 + (p) * INTEL_PIPE_STEP)
#define   PLANE_CTL_ENABLE      (1u << 31)
#define   PLANE_CTL_FORMAT_MASK (0x1Fu << 23)   /* ICL+: bits 27:23 */
#define   PLANE_CTL_FORMAT_XRGB8888 (4u << 24)
#define   PLANE_CTL_TILED_MASK  (7u << 10)      /* 0 = linear */
#define INTEL_PLANE_STRIDE(p)   (0x70188 + (p) * INTEL_PIPE_STEP)  /* linear: 64-byte units */
#define INTEL_PLANE_POS(p)      (0x7018C + (p) * INTEL_PIPE_STEP)  /* y << 16 | x */
#define INTEL_PLANE_SIZE(p)     (0x70190 + (p) * INTEL_PIPE_STEP)  /* height-1 << 16 | width-1 */
#define INTEL_PLANE_SURF(p)     (0x7019C + (p) * INTEL_PIPE_STEP)  /* graphics address, 4 KiB */
#define   PLANE_SURF_ADDR_MASK  0xFFFFF000u
#define INTEL_PLANE_OFFSET(p)   (0x701A4 + (p) * INTEL_PIPE_STEP)  /* y << 16 | x */

/* The cursor plane. */
#define INTEL_CURCNTR(p)        (0x70080 + (p) * INTEL_PIPE_STEP)
#define   CURSOR_MODE_MASK      0x27u
#define   CURSOR_MODE_64_ARGB   0x27u
#define   CURSOR_ARB_SLOTS_1    (1u << 28)      /* ADL-P workaround 22012358565 */
#define INTEL_CURBASE(p)        (0x70084 + (p) * INTEL_PIPE_STEP)  /* writing it arms the update */
#define INTEL_CURPOS(p)         (0x70088 + (p) * INTEL_PIPE_STEP)  /* sign-magnitude y, x */
#define   CURPOS_Y_SIGN         (1u << 31)
#define   CURPOS_X_SIGN         (1u << 15)
/* The cursor's share of the pipe's display buffer (DDB): blocks start..end,
   end inclusive; and its level-0 watermark. The firmware sets these up for
   a cursor it uses, or not at all. */
#define INTEL_CUR_BUF_CFG(p)    (0x7017C + (p) * INTEL_PIPE_STEP)
#define   BUF_START(v)          ((v) & 0x1FFF)
#define   BUF_END(v)            (((v) >> 16) & 0x1FFF)
#define INTEL_CUR_WM0(p)        (0x70140 + (p) * INTEL_PIPE_STEP)
#define   WM_EN                 (1u << 31)
#define   WM_BLOCKS(v)          ((v) & 0x1FFF)

/* Pipe scalers: two per pipe, 0x800 apart from pipe to pipe. */
#define INTEL_PS_CTRL(p, n)     (0x68180 + (p) * 0x800 + (n) * 0x100)
#define   PS_SCALER_EN          (1u << 31)
#define   PS_BINDING_MASK       (7u << 25)      /* 0 = the pipe; n+1 = plane n */
#define INTEL_PS_WIN_POS(p, n)  (0x68170 + (p) * 0x800 + (n) * 0x100)  /* x << 16 | y */
#define INTEL_PS_WIN_SZ(p, n)   (0x68174 + (p) * 0x800 + (n) * 0x100)  /* w << 16 | h */

/* Which port (DDI) a transcoder drives, and how. */
#define INTEL_TRANS_DDI_FUNC_CTL(t) (0x60400 + (t) * INTEL_PIPE_STEP)
#define   DDI_FUNC_ENABLE       (1u << 31)
#define   DDI_FUNC_PORT(v)      ((int)(((v) >> 27) & 0xF) - 1)  /* port + 1 in 30:27 */
#define   DDI_FUNC_MODE(v)      (((v) >> 24) & 7)
#define   DDI_MODE_HDMI         0
#define   DDI_MODE_DVI          1
#define   DDI_MODE_DP_SST       2
#define   DDI_MODE_DP_MST       3
/* Ports: A, B, C are the combo PHYs; D..I are Type-C ports TC1..TC6. */
#define INTEL_PORT_TC1          3

/* Power wells: request (odd) and state (even) bits, two per well, in
   PWR_WELL_CTL2 (the driver's request register). Wells: index 0..3 = PW1..PW4,
   4 = PW5 (Tiger Lake), 5..8 = PW_A..PW_D (display 13). */
#define INTEL_PWR_WELL_CTL2     0x45404
#define   PWR_WELL_STATE(i)     (1u << ((i) * 2))
#define   PWR_WELL_REQ(i)       (2u << ((i) * 2))

/* GMBUS: the display's I2C master, for HDMI and DVI monitors' DDC. In the
   PCH display block at 0xC0000. */
#define INTEL_GMBUS0            0xC5100   /* pin pair | rate */
#define INTEL_GMBUS1            0xC5104   /* command */
#define   GMBUS_SW_CLR_INT      (1u << 31)
#define   GMBUS_SW_RDY          (1u << 30)
#define   GMBUS_CYCLE_WAIT      (1u << 25)
#define   GMBUS_CYCLE_INDEX     (2u << 25)
#define   GMBUS_CYCLE_STOP      (4u << 25)
#define   GMBUS_BYTE_COUNT(n)   ((uint32_t)(n) << 16)
#define   GMBUS_INDEX(i)        ((uint32_t)(i) << 8)
#define   GMBUS_ADDR(a)         ((uint32_t)(a) << 1)
#define   GMBUS_READ            1u
#define INTEL_GMBUS2            0xC5108   /* status */
#define   GMBUS_INUSE           (1u << 15)
#define   GMBUS_HW_WAIT_PHASE   (1u << 14)
#define   GMBUS_HW_RDY          (1u << 11)
#define   GMBUS_SATOER          (1u << 10)  /* no acknowledge: nobody there */
#define   GMBUS_ACTIVE          (1u << 9)
#define INTEL_GMBUS3            0xC510C   /* data, 4 bytes, the first in bits 7:0 */
#define INTEL_GMBUS4            0xC5110   /* interrupt mask */
/* Pin pairs on Tiger Lake's and Alder Lake's PCH (i915's gmbus_pins_icp):
   1..3 = ports A..C, 9..14 = TC1..TC6. The numbers follow i915's names
   (GMBUS_PIN_9_TC1); their enum was not fetched, so the backend tries the
   others when the expected one finds no monitor. */

/* DP AUX channels: DisplayPort's side channel, for DP and eDP monitors'
   EDID (I2C over AUX). One per port, 0x100 apart. */
#define INTEL_AUX_CTL(port)     (0x64010 + (port) * 0x100)
#define INTEL_AUX_DATA(port, i) (0x64014 + (port) * 0x100 + (i) * 4)  /* 5 words, big-endian */
#define   AUX_SEND_BUSY         (1u << 31)
#define   AUX_DONE              (1u << 30)
#define   AUX_INTERRUPT         (1u << 29)
#define   AUX_TIME_OUT_ERROR    (1u << 28)
#define   AUX_TIME_OUT_MAX      (3u << 26)
#define   AUX_RECEIVE_ERROR     (1u << 25)
#define   AUX_MESSAGE_SIZE(n)   ((uint32_t)(n) << 20)
#define   AUX_MESSAGE_SIZE_OF(v) (((v) >> 20) & 0x1F)
#define   AUX_FW_SYNC_PULSE(n)  ((uint32_t)((n) - 1) << 5)
#define   AUX_SYNC_PULSE(n)     ((uint32_t)((n) - 1))

/* The global GTT: 64-bit entries, one per 4 KiB page of graphics memory.
   Gen12 needs no flush after changing one (i915's gen8_ggtt_invalidate
   writes nothing there). */
#define INTEL_GGTT_OFFSET       0x800000  /* in BAR0 */
#define   GGTT_PTE_PRESENT      1ull
#define   GGTT_PTE_ADDR_MASK    0x3FFFFFFFF000ull
