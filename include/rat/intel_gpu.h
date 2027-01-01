#pragma once

/*
 * Intel integrated graphics: the display engine's registers, at their byte
 * offset in BAR0 (GTTMMADR: 16 MiB, the registers in the first half and the
 * global GTT from 8 MiB; Haswell's is 4 MiB, the GTT from 2 MiB).
 *
 *   display  7      Haswell (HD 4x00, 5000, Iris 5100, Iris Pro 5200)
 *            8      Broadwell (HD 5300 to 6000, Iris 6100, Iris Pro 6200)
 *            9      Skylake to Comet Lake (HD 510 to 580, HD and UHD 610 to
 *                   655), and Apollo Lake (HD 500, 505)
 *            10     Gemini Lake (UHD 600, 605)
 *            12, 13 Tiger Lake, Rocket Lake, Alder Lake, Raptor Lake
 *
 * From display 9 on the planes and scalers are the "universal" ones; 7 and
 * 8 have the older primary plane (DSP*) and panel fitter (PF_*).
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
 * Up to display 10 a laptop's panel has a transcoder of its own, EDP, at
 * 0x6F000 and 0x7F000: the same steps, as number 15.
 *
 * The numbers for display 7 to 10 were checked against i915 of Linux 6.12
 * (i915_reg.h, display/i9xx_plane_regs.h and the files above), and, except
 * Haswell's own, in Intel's Programmer's Reference Manuals ("PRM"): for
 * Broadwell volumes 2c and 11, for Kaby Lake (Skylake's display) 2c and 12.
 */

#include <stdint.h>

#define INTEL_PCI_VENDOR        0x8086
#define INTEL_PIPE_STEP         0x1000
#define INTEL_PIPES             4       /* A..D (Rocket Lake has A..C) */

#define INTEL_TRANS_EDP         15      /* display 7 to 10: any pipe, always port A */

/* Transcoder: the timing generator. TRANSCONF sits in the pipe's block. */
#define INTEL_TRANSCONF(t)      (0x70008 + (t) * INTEL_PIPE_STEP)
#define   TRANSCONF_ENABLE      (1u << 31)      /* asked for */
#define   TRANSCONF_STATE       (1u << 30)      /* actually running */
#define   TRANSCONF_INTERLACED  (3u << 21)      /* 0 = progressive */
#define INTEL_PIPE_SCANLINE(p)  (0x70000 + (p) * INTEL_PIPE_STEP)  /* the line being sent */
#define   SCANLINE(v)           ((v) & 0x1FFF)
#define INTEL_TRANS_HTOTAL(t)   (0x60000 + (t) * INTEL_PIPE_STEP)  /* total-1 << 16 | active-1 */
#define INTEL_TRANS_VTOTAL(t)   (0x6000C + (t) * INTEL_PIPE_STEP)
#define INTEL_PIPESRC(p)        (0x6001C + (p) * INTEL_PIPE_STEP)  /* width-1 << 16 | height-1 */

/* Universal plane 1, the pipe's primary plane. */
#define INTEL_PLANE_CTL(p)      (0x70180 + (p) * INTEL_PIPE_STEP)
#define   PLANE_CTL_ENABLE      (1u << 31)
#define   PLANE_CTL_FORMAT_MASK (0x1Fu << 23)   /* ICL+: bits 27:23 */
#define   PLANE_CTL_FORMAT_MASK_SKL (0xFu << 24)  /* display 9, 10: bits 27:24 */
#define   PLANE_CTL_PIPE_GAMMA  (1u << 30)      /* display 9 */
#define   PLANE_CTL_PIPE_CSC    (1u << 23)      /* display 9 */
#define   PLANE_CTL_ORDER_RGBX  (1u << 20)      /* red in the low byte */
#define   PLANE_CTL_ROTATE_MASK 3u
#define   PLANE_CTL_FORMAT_XRGB8888 (4u << 24)
#define   PLANE_CTL_TILED_MASK  (7u << 10)      /* 0 = linear */
#define INTEL_PLANE_STRIDE(p)   (0x70188 + (p) * INTEL_PIPE_STEP)  /* linear: 64-byte units */
#define INTEL_PLANE_POS(p)      (0x7018C + (p) * INTEL_PIPE_STEP)  /* y << 16 | x */
#define INTEL_PLANE_SIZE(p)     (0x70190 + (p) * INTEL_PIPE_STEP)  /* height-1 << 16 | width-1 */
#define INTEL_PLANE_SURF(p)     (0x7019C + (p) * INTEL_PIPE_STEP)  /* graphics address, 4 KiB */
#define   PLANE_SURF_ADDR_MASK  0xFFFFF000u
#define INTEL_PLANE_OFFSET(p)   (0x701A4 + (p) * INTEL_PIPE_STEP)  /* y << 16 | x */

#define INTEL_PLANE_COLOR_CTL(p) (0x701CC + (p) * INTEL_PIPE_STEP)  /* display 10 on */
#define   PLANE_COLOR_PIPE_GAMMA (1u << 30)     /* display 10 */
#define   PLANE_COLOR_PIPE_CSC  (1u << 23)      /* display 10 */

/* Display 7 and 8: the primary plane (i915's DSPCNTR, ...). Control,
   stride, surface and offset are where the universal plane has them, with
   other contents: the stride is in bytes, and there is no size (the plane
   fills the pipe's source). */
#define   DSP_ENABLE            (1u << 31)
#define   DSP_PIPE_GAMMA        (1u << 30)
#define   DSP_FORMAT_MASK       (0xFu << 26)
#define   DSP_FORMAT_XRGB8888   (6u << 26)      /* i915's BGRX888: blue in the low byte */
#define   DSP_PIPE_CSC          (1u << 24)
#define   DSP_ROTATE_180        (1u << 15)
#define   DSP_TILED             (1u << 10)

/* The cursor plane. */
#define INTEL_CURCNTR(p)        (0x70080 + (p) * INTEL_PIPE_STEP)
#define   CURSOR_MODE_MASK      0x27u
#define   CURSOR_MODE_64_ARGB   0x27u
#define   CURSOR_PIPE_GAMMA     (1u << 26)      /* up to display 10: as the plane has them */
#define   CURSOR_PIPE_CSC       (1u << 24)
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
/* Display 7 and 8 have fixed buffers and one watermark register per pipe,
   the cursor's in the low byte; and three low-power levels for the whole
   display, each used only if enabled. */
#define INTEL_WM0_PIPE(p)       ((p) == 2 ? 0x45200 : 0x45100 + (p) * 4)
#define INTEL_WM_LP(n)          (0x45108 + (n) * 4)     /* n = 0..2: WM1_LP .. WM3_LP */
#define   WM_LP_EN              (1u << 31)
#define   WM_CURSOR(v)          ((v) & 0xFF)

/* Pipe scalers: two per pipe (display 9, 10: pipe C has one), 0x800 apart
   from pipe to pipe. */
#define INTEL_PS_CTRL(p, n)     (0x68180 + (p) * 0x800 + (n) * 0x100)
#define   PS_SCALER_EN          (1u << 31)
#define   PS_BINDING_MASK       (7u << 25)      /* 0 = the pipe; n+1 = plane n */
#define INTEL_PS_WIN_POS(p, n)  (0x68170 + (p) * 0x800 + (n) * 0x100)  /* x << 16 | y */
#define INTEL_PS_WIN_SZ(p, n)   (0x68174 + (p) * 0x800 + (n) * 0x100)  /* w << 16 | h */

#define INTEL_PS_VPHASE(p, n)   (0x68188 + (p) * 0x800 + (n) * 0x100)  /* Y << 16 | RGB */
#define INTEL_PS_HPHASE(p, n)   (0x68194 + (p) * 0x800 + (n) * 0x100)
#define   PS_PHASE_MASK         0xFFFEu
#define   PS_PHASE_TRIP         1u

/* Display 7 and 8: the panel fitter, one per pipe. */
#define INTEL_PF_CTL(p)         (0x68080 + (p) * 0x800)
#define   PF_ENABLE             (1u << 31)
#define   PF_PIPE_SEL_HSW(p)    ((uint32_t)(p) << 29)   /* Haswell: which pipe uses it */
#define   PF_PIPE_SEL_HSW_OF(v) ((int)(((v) >> 29) & 3))
#define   PF_FILTER_MED_3X3     (1u << 23)
#define INTEL_PF_WIN_POS(p)     (0x68070 + (p) * 0x800)  /* x << 16 | y */
#define INTEL_PF_WIN_SZ(p)      (0x68074 + (p) * 0x800)  /* w << 16 | h; arms the update */

/* Which port (DDI) a transcoder drives, and how. */
#define INTEL_TRANS_DDI_FUNC_CTL(t) (0x60400 + (t) * INTEL_PIPE_STEP)
#define   DDI_FUNC_ENABLE       (1u << 31)
#define   DDI_FUNC_PORT(v)      ((int)(((v) >> 27) & 0xF) - 1)  /* port + 1 in 30:27 */
#define   DDI_FUNC_PORT_HSW(v)  ((int)(((v) >> 28) & 7))        /* display 7 to 10: port in 30:28 */
#define   DDI_FUNC_EDP_INPUT(v) (((v) >> 12) & 7)       /* the EDP transcoder's pipe: */
#define   DDI_EDP_INPUT_A_ON    0       /* A, past Haswell's panel fitter */
#define   DDI_EDP_INPUT_A_ONOFF 4
#define   DDI_EDP_INPUT_B_ONOFF 5
#define   DDI_EDP_INPUT_C_ONOFF 6
#define   DDI_FUNC_MODE(v)      (((v) >> 24) & 7)
#define   DDI_MODE_HDMI         0
#define   DDI_MODE_DVI          1
#define   DDI_MODE_DP_SST       2
#define   DDI_MODE_DP_MST       3
#define   DDI_MODE_FDI          4       /* display 7, 8: to the PCH, for VGA */
/* Ports: A, B, C are the combo PHYs; D..I are Type-C ports TC1..TC6. */
#define INTEL_PORT_TC1          3

/* Power wells: request (odd) and state (even) bits, two per well, in
   PWR_WELL_CTL2 (the driver's request register). Wells: index 0..3 = PW1..PW4,
   4 = PW5 (Tiger Lake), 5..8 = PW_A..PW_D (display 13). Display 9 and 10:
   14 = PW1, 15 = PW2. Display 7 and 8: 15, the only one. CTL1 holds the
   firmware's requests. */
#define INTEL_PWR_WELL_CTL1     0x45400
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

/* Other PCHs (gmbus_pins, _skl, _bxt, _cnp): beside display 7 and 8, and
   beside Skylake and Kaby Lake, 5 = port B, 4 = C, 6 = D (2 = VGA); on
   Apollo and Gemini Lake 1 = B, 2 = C; beside Coffee Lake and later 1 = B,
   2 = C, 4 = D. A Kaby or Coffee Lake can sit beside either kind. */
/* GMBUS stops answering if its clock is gated during a transfer (i915's
   pch_gmbus_clock_gating, bxt_gmbus_clock_gating). */
#define INTEL_SOUTH_DSPCLK_GATE 0xC2020   /* Skylake's PCH and the ones after */
#define   PCH_GMBUS_GATING_DIS  (1u << 31)
#define   PCH_LP_PARTITION_ON   (1u << 12)  /* Haswell's, Broadwell's U and Y: the same register */
#define INTEL_CLKGATE_DIS_4     0x4653C   /* Apollo and Gemini Lake */
#define   BXT_GMBUS_GATING_DIS  (1u << 14)

/* DP AUX channels: DisplayPort's side channel, for DP and eDP monitors'
   EDID (I2C over AUX). One per port, 0x100 apart. */
#define INTEL_AUX_CTL(port)     (0x64010 + (port) * 0x100)
#define INTEL_AUX_DATA(port, i) (0x64014 + (port) * 0x100 + (i) * 4)  /* 5 words, big-endian */
/* Panel self refresh, up to display 10: while on, the hardware uses the
   panel's AUX channel by itself. */
#define INTEL_SRD_CTL_HSW       0x64800
#define INTEL_SRD_CTL_EDP       0x6F800   /* display 8 to 10 */
#define INTEL_PSR2_CTL_EDP      0x6F900   /* display 9, 10 */
#define   SRD_ENABLE            (1u << 31)
#define INTEL_AUX_PCH           0x80000   /* display 7, 8: ports B..D are this much higher */
#define   AUX_TIME_OUT_600US    (1u << 26)
#define   AUX_PRECHARGE_2US(n)  ((uint32_t)(n) << 16)   /* display 7, 8 */
#define   AUX_CLOCK_DIVIDER(v)  ((v) & 0x7FFu)          /* display 7, 8: to 2 MHz */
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
/* Haswell: 32-bit entries from 2 MiB; address bits 38:32 in bits 10:4. */
#define INTEL_GGTT_OFFSET_HSW   0x200000
#define   GGTT_PTE_HSW(phys)    ((uint32_t)(phys) | (uint32_t)((phys) >> 28 & 0x7F0) | 1u)
/* Up to display 9 (not Apollo Lake): written after changing entries. */
#define INTEL_GFX_FLSH_CNTL     0x101008
#define   GFX_FLSH_CNTL_EN      1u
