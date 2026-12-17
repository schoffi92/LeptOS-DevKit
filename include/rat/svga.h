#pragma once

/*
 * VMware SVGA II, the graphics card VMware emulates and VirtualBox offers as
 * "VMSVGA" (PCI 15AD:0405): the registers and FIFO commands LeptOS uses.
 * The display server's svga.c drives the card; the kernel only resets it
 * when it takes the screen back for a panic (console.c).
 *
 * The card has three BARs:
 *   BAR0  I/O ports: write a register's number to base + SVGA_INDEX_PORT,
 *         then read or write its value at base + SVGA_VALUE_PORT (32-bit)
 *   BAR1  video memory: the screen is at FB_OFFSET in it, BYTES_PER_LINE
 *         apart, once SVGA mode is on (ENABLE)
 *   BAR2  the FIFO: a ring of 32-bit words the driver writes commands into
 *         (UPDATE: "show this rectangle"; the cursor), and its registers
 *
 * Numbers from VMware's published svga_reg.h (the SVGA device interface).
 */

#define SVGA_PCI_VENDOR    0x15AD
#define SVGA_PCI_DEVICE    0x0405

#define SVGA_INDEX_PORT    0
#define SVGA_VALUE_PORT    1

#define SVGA_MAGIC         0x900000u
#define SVGA_ID_2          ((SVGA_MAGIC << 8) | 2)

/* Registers (numbers written to the index port). */
enum {
    SVGA_REG_ID              = 0,
    SVGA_REG_ENABLE          = 1,
    SVGA_REG_WIDTH           = 2,
    SVGA_REG_HEIGHT          = 3,
    SVGA_REG_MAX_WIDTH       = 4,
    SVGA_REG_MAX_HEIGHT      = 5,
    SVGA_REG_DEPTH           = 6,
    SVGA_REG_BITS_PER_PIXEL  = 7,
    SVGA_REG_RED_MASK        = 9,
    SVGA_REG_GREEN_MASK      = 10,
    SVGA_REG_BLUE_MASK       = 11,
    SVGA_REG_BYTES_PER_LINE  = 12,
    SVGA_REG_FB_START        = 13,
    SVGA_REG_FB_OFFSET       = 14,
    SVGA_REG_VRAM_SIZE       = 15,
    SVGA_REG_FB_SIZE         = 16,
    SVGA_REG_CAPABILITIES    = 17,
    SVGA_REG_MEM_START       = 18,
    SVGA_REG_MEM_SIZE        = 19,
    SVGA_REG_CONFIG_DONE     = 20,
    SVGA_REG_SYNC            = 21,
    SVGA_REG_BUSY            = 22,
    SVGA_REG_GUEST_ID        = 23,
};

/* SVGA_REG_CAPABILITIES bits. */
#define SVGA_CAP_RECT_COPY         0x00000002
#define SVGA_CAP_CURSOR            0x00000020
#define SVGA_CAP_CURSOR_BYPASS     0x00000040
#define SVGA_CAP_CURSOR_BYPASS_2   0x00000080
#define SVGA_CAP_8BIT_EMULATION    0x00000100
#define SVGA_CAP_ALPHA_CURSOR      0x00000200
#define SVGA_CAP_3D                0x00004000
#define SVGA_CAP_EXTENDED_FIFO     0x00008000
#define SVGA_CAP_IRQMASK           0x00040000

/* FIFO registers: 32-bit words at the start of BAR2. MIN..STOP are byte
   offsets into the FIFO; commands go in [MIN, MAX), a ring. */
enum {
    SVGA_FIFO_MIN            = 0,
    SVGA_FIFO_MAX            = 1,
    SVGA_FIFO_NEXT_CMD       = 2,
    SVGA_FIFO_STOP           = 3,
    /* Present only with SVGA_CAP_EXTENDED_FIFO, if MIN leaves room: */
    SVGA_FIFO_CAPABILITIES   = 4,
    SVGA_FIFO_FLAGS          = 5,
    SVGA_FIFO_FENCE          = 6,
    SVGA_FIFO_3D_HWVERSION   = 7,
    SVGA_FIFO_PITCHLOCK      = 8,
    SVGA_FIFO_CURSOR_ON      = 9,
    SVGA_FIFO_CURSOR_X       = 10,
    SVGA_FIFO_CURSOR_Y       = 11,
    SVGA_FIFO_CURSOR_COUNT   = 12,
    SVGA_FIFO_CURSOR_LAST_UPDATED = 13,
    SVGA_FIFO_NUM_REGS       = 291,
};

/* SVGA_FIFO_CAPABILITIES bits. */
#define SVGA_FIFO_CAP_CURSOR_BYPASS_3  (1 << 4)

/* FIFO commands: the command's number, then its words. */
enum {
    SVGA_CMD_UPDATE               = 1,    /* x, y, width, height */
    SVGA_CMD_DEFINE_ALPHA_CURSOR  = 22,   /* id, hot x, hot y, width, height, then ARGB pixels */
};
