/*
 * devices.c: the devices Linux needs for a console and a clock, as a PC
 * has had them from the start: two 8259 interrupt controllers, an 8254
 * timer, a 16550 serial port (the console) and the battery-backed clock.
 * Every other port reads as all ones: nothing there.
 */

#include <pthread.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "guest.h"

int guest_over;

uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

/* ---- 8259: interrupts ----------------------------------------------------- */

static struct pic {
    uint8_t line, irr, isr, imr, base, elcr;
    uint8_t init;               /* the next of ICW2..4 to come, 0: none */
    uint8_t want4, auto_eoi, read_isr, special;
} pic[2];

static void line(int irq, int up)
{
    struct pic *p = &pic[irq >> 3];
    uint8_t bit = (uint8_t)(1 << (irq & 7));
    if (p->elcr & bit)
        p->irr = up ? p->irr | bit : p->irr & ~bit;
    else if (up && !(p->line & bit))
        p->irr |= bit;
    else if (!up)
        p->irr &= (uint8_t)~bit;
    p->line = up ? p->line | bit : p->line & (uint8_t)~bit;
}

/* The request that wins at this controller, or -1. */
static int wins(const struct pic *p, uint8_t irr)
{
    irr &= (uint8_t)~p->imr;
    for (int i = 0; i < 8; i++) {
        if (irr >> i & 1 && !(p->special && p->isr >> i & 1))
            return i;
        if (p->isr >> i & 1 && !p->special)
            return -1;
    }
    return -1;
}

static int second(void) { return wins(&pic[1], pic[1].irr); }

static int first(void)
{
    int s = second();
    /* The second controller's requests may nest behind one of its own. */
    if (s >= 0 && pic[0].isr == 4 && !(pic[0].imr & 4))
        return wins(&pic[0], pic[0].irr & 3) >= 0 ? wins(&pic[0], pic[0].irr & 3) : 2;
    return wins(&pic[0], (uint8_t)((pic[0].irr & ~4) | (s >= 0 ? 4 : 0)));
}

int pic_pending(void)
{
    int i = first();
    return i < 0 ? -1 : i == 2 ? pic[1].base + second() : pic[0].base + i;
}

static void take(struct pic *p, int i)
{
    if (!(p->elcr >> i & 1))
        p->irr &= (uint8_t)~(1 << i);
    if (!p->auto_eoi)
        p->isr |= (uint8_t)(1 << i);
}

void pic_taken(void)
{
    int i = first();
    if (i == 2)
        take(&pic[1], second());
    if (i >= 0)
        take(&pic[0], i);
}

static void pic_write(struct pic *p, int a0, uint8_t v)
{
    if (!a0 && v & 0x10) {
        uint8_t elcr = p->elcr, up = p->line;
        memset(p, 0, sizeof *p);
        p->elcr = elcr;
        p->line = up;
        p->init = 2;
        p->want4 = v & 1;
    } else if (!a0 && v & 8) {
        if (v & 2)
            p->read_isr = v & 1;
        if (v & 0x40)
            p->special = v >> 5 & 1;
    } else if (!a0) {
        if (v >> 5 == 3 || v >> 5 == 7) {
            p->isr &= (uint8_t)~(1 << (v & 7));
        } else if (v & 0x20) {
            p->isr &= (uint8_t)(p->isr - 1);        /* the lowest: the most urgent */
        }
    } else if (p->init == 2) {
        p->base = v & 0xF8;
        p->init = 3;
    } else if (p->init == 3) {
        p->init = p->want4 ? 4 : 0;
    } else if (p->init == 4) {
        p->auto_eoi = v >> 1 & 1;
        p->init = 0;
    } else {
        p->imr = v;
    }
}

/* ---- 8254: the timer ------------------------------------------------------- */

#define PIT_HZ 1193182u

static struct counter {
    uint8_t mode, access, high_next, write_low, latched_bytes, has_status, status;
    uint16_t latch;
    uint32_t reload;            /* 0: not counting yet */
    uint64_t start;             /* ns: when it was loaded */
    uint64_t fired;             /* ends of it so far */
    uint64_t missed;            /* ... that raised no interrupt of their own */
} pit[3];
static uint8_t gate2, port61;

static uint64_t ticks(const struct counter *c)
{
    return (uint64_t)((unsigned __int128)(now_ns() - c->start) * PIT_HZ / 1000000000u);
}

static int periodic(const struct counter *c) { return c->mode == 2 || c->mode == 3; }

static uint16_t count(const struct counter *c)
{
    if (!c->reload)
        return 0;
    uint64_t t = ticks(c);
    if (c->mode == 3)
        t *= 2;
    return (uint16_t)(periodic(c) ? c->reload - t % c->reload : c->reload - t);
}

static int output(const struct counter *c)
{
    if (!c->reload)
        return c->mode != 0;
    uint64_t t = ticks(c);
    switch (c->mode) {
    case 2:  return t % c->reload != c->reload - 1;
    case 3:  return t % c->reload < (c->reload + 1) / 2;
    case 4:
    case 5:  return t != c->reload;
    default: return t >= c->reload;
    }
}

static void pit_load(struct counter *c, uint32_t v)
{
    c->reload = v ? v : 0x10000;
    c->start = now_ns();
    c->fired = c->missed = 0;
}

static void pit_write(int n, uint8_t v)
{
    struct counter *c = &pit[n];
    if (c->access == 1) {
        pit_load(c, v);
    } else if (c->access == 2) {
        pit_load(c, (uint32_t)v << 8);
    } else if (!c->high_next) {
        c->write_low = v;
        c->high_next = 1;
        if (c->mode == 0)
            c->reload = 0;
    } else {
        c->high_next = 0;
        pit_load(c, c->write_low | (uint32_t)v << 8);
    }
}

static void latch(struct counter *c)
{
    if (!c->latched_bytes) {
        c->latch = count(c);
        c->latched_bytes = c->access == 3 ? 2 : 1;
        if (c->access == 2)
            c->latch >>= 8;
    }
}

static void pit_command(uint8_t v)
{
    if (v >> 6 == 3) {                              /* read back */
        for (int i = 0; i < 3; i++) {
            struct counter *c = &pit[i];
            if (!(v >> (i + 1) & 1))
                continue;
            if (!(v & 0x20))
                latch(c);
            if (!(v & 0x10)) {
                c->status = (uint8_t)(output(c) << 7 | !c->reload << 6 | c->access << 4 | c->mode << 1);
                c->has_status = 1;
            }
        }
        return;
    }
    struct counter *c = &pit[v >> 6];
    if (!(v >> 4 & 3)) {
        latch(c);
        return;
    }
    memset(c, 0, sizeof *c);
    c->access = v >> 4 & 3;
    c->mode = v >> 1 & 7;
    if (c->mode > 5)
        c->mode -= 4;
    if (c == &pit[0])
        line(0, 0);
}

static uint8_t pit_read(int n)
{
    static uint8_t high[3];
    struct counter *c = &pit[n];
    if (c->has_status) {
        c->has_status = 0;
        return c->status;
    }
    if (c->latched_bytes) {
        uint8_t v = (uint8_t)c->latch;
        c->latch >>= 8;
        c->latched_bytes--;
        return v;
    }
    uint16_t now = count(c);
    if (c->access == 3)
        high[n] ^= 1;
    return (uint8_t)(c->access == 2 || (c->access == 3 && !high[n]) ? now >> 8 : now);
}

/* A guest that is busy gets one interrupt for several late ends. A guest that
   counts them would have a slow clock, so the missed ones follow while it is
   idle (not at once: a slow computer would do nothing else). */
static uint64_t pit_tick(int idle)
{
    struct counter *c = &pit[0];
    if (!c->reload)
        return UINT64_MAX;
    uint64_t ends = periodic(c) ? ticks(c) / c->reload : ticks(c) >= c->reload;
    if (ends > c->fired) {
        c->missed += ends - c->fired - 1;
        c->fired = ends;
        line(0, 0);
        line(0, 1);
    } else if (idle && c->missed && !((pic[0].irr | pic[0].isr) & 1)) {
        c->missed--;
        line(0, 0);
        line(0, 1);
    }
    if (!periodic(c) && c->fired)
        return UINT64_MAX;
    return c->start + (uint64_t)((unsigned __int128)(c->fired + 1) * c->reload * 1000000000u / PIT_HZ) + 1;
}

/* ---- 16550: the console ------------------------------------------------------ */

static struct {
    uint8_t ier, lcr, mcr, scr, fcr, dll, dlm, sent;
} com = { .sent = 1 };
static uint8_t keys[256];       /* typed, not read by the guest yet */
static unsigned key_in, key_out;
static pthread_mutex_t key_lock = PTHREAD_MUTEX_INITIALIZER;
static char out[512];
static size_t out_size;

static void flush(void)
{
    for (size_t at = 0; at < out_size;) {
        ssize_t n = write(1, out + at, out_size - at);
        if (n <= 0)
            break;
        at += (size_t)n;
    }
    out_size = 0;
}

int serial_type(uint8_t c)
{
    pthread_mutex_lock(&key_lock);
    int room = key_in - key_out < sizeof keys;
    if (room)
        keys[key_in++ % sizeof keys] = c;
    pthread_mutex_unlock(&key_lock);
    return room;
}

static int has_key(void)
{
    pthread_mutex_lock(&key_lock);
    int any = key_in != key_out;
    pthread_mutex_unlock(&key_lock);
    return any;
}

static uint8_t serial_reason(void)
{
    if (com.ier & 1 && has_key())
        return 4;
    if (com.ier & 2 && com.sent)
        return 2;
    return 1;                                       /* none */
}

static void serial_line(void)
{
    line(4, com.mcr & 8 && serial_reason() != 1);
}

static uint8_t serial_read(unsigned r)
{
    uint8_t v = 0;
    switch (r) {
    case 0:
        if (com.lcr & 0x80)
            return com.dll;
        pthread_mutex_lock(&key_lock);
        if (key_in != key_out)
            v = keys[key_out++ % sizeof keys];
        pthread_mutex_unlock(&key_lock);
        break;
    case 1:
        return com.lcr & 0x80 ? com.dlm : com.ier;
    case 2:
        v = serial_reason();
        if (v == 2)
            com.sent = 0;                           /* told once */
        v |= com.fcr & 1 ? 0xC0 : 0;
        break;
    case 3: return com.lcr;
    case 4: return com.mcr;
    case 5: return (uint8_t)(0x60 | has_key());     /* whatever is sent is gone at once */
    case 6:
        return com.mcr & 0x10 ? (uint8_t)((com.mcr & 2) << 3 | (com.mcr & 1) << 5 | (com.mcr & 0xC) << 4)
                              : 0xB0;               /* somebody listens */
    case 7: return com.scr;
    }
    serial_line();
    return v;
}

static void serial_write(unsigned r, uint8_t v)
{
    switch (r) {
    case 0:
        if (com.lcr & 0x80) {
            com.dll = v;
            break;
        }
        if (!(com.mcr & 0x10)) {
            out[out_size++] = (char)v;
            if (v == '\n' || out_size == sizeof out)
                flush();
        }
        com.sent = 0;
        serial_line();
        com.sent = 1;
        break;
    case 1:
        if (com.lcr & 0x80) {
            com.dlm = v;
            break;
        }
        if (v & 2 && !(com.ier & 2))
            com.sent = 1;
        com.ier = v & 15;
        break;
    case 2: com.fcr = v; break;
    case 3: com.lcr = v; break;
    case 4: com.mcr = v & 0x1F; break;
    case 7: com.scr = v; break;
    }
    serial_line();
}

/* ---- The clock ----------------------------------------------------------------- */

static uint8_t cmos_index;

static uint8_t bcd(int v) { return (uint8_t)(v / 10 << 4 | v % 10); }

static uint8_t cmos_read(void)
{
    time_t t = time(NULL);
    struct tm tm;
    gmtime_r(&t, &tm);
    switch (cmos_index) {
    case 0x00: return bcd(tm.tm_sec);
    case 0x02: return bcd(tm.tm_min);
    case 0x04: return bcd(tm.tm_hour);
    case 0x06: return (uint8_t)(tm.tm_wday + 1);
    case 0x07: return bcd(tm.tm_mday);
    case 0x08: return bcd(tm.tm_mon + 1);
    case 0x09: return bcd(tm.tm_year % 100);
    case 0x32: return bcd(19 + tm.tm_year / 100);
    case 0x0A: return 0x26;
    case 0x0B: return 0x02;                         /* 24 hours, BCD */
    case 0x0D: return 0x80;                         /* the battery is good */
    default:   return 0;
    }
}

/* ---- Ports ----------------------------------------------------------------------- */

static uint8_t read8(unsigned port)
{
    switch (port) {
    case 0x20: case 0xA0: {
        const struct pic *p = &pic[port >> 7];
        return p->read_isr ? p->isr : p->irr;
    }
    case 0x21: return pic[0].imr;
    case 0xA1: return pic[1].imr;
    case 0x4D0: return pic[0].elcr;
    case 0x4D1: return pic[1].elcr;
    case 0x40: case 0x41: case 0x42: return pit_read((int)port - 0x40);
    case 0x61: return (uint8_t)(port61 | output(&pit[2]) << 5);
    case 0x64: return 0xFD;     /* no keyboard controller, but not a busy one: Linux
                                   waits for that, 65536 looks, before a restart */
    case 0x71: return cmos_read();
    }
    return port >= 0x3F8 && port <= 0x3FF ? serial_read(port - 0x3F8) : 0xFF;
}

static void write8(unsigned port, uint8_t v)
{
    switch (port) {
    case 0x20: case 0x21: pic_write(&pic[0], port & 1, v); return;
    case 0xA0: case 0xA1: pic_write(&pic[1], port & 1, v); return;
    case 0x4D0: pic[0].elcr = v & 0xF8; return;
    case 0x4D1: pic[1].elcr = v & 0xDE; return;
    case 0x40: case 0x41: case 0x42: pit_write((int)port - 0x40, v); return;
    case 0x43: pit_command(v); return;
    case 0x61:
        port61 = v & 3;
        if (v & 1 && !gate2 && pit[2].reload)       /* the gate opens: from the top */
            pit_load(&pit[2], pit[2].reload);
        gate2 = v & 1;
        return;
    case 0x64:
        if (v == 0xFE)                              /* the keyboard controller's reset */
            guest_over = 1;
        return;
    case 0x70: cmos_index = v & 0x7F; return;
    }
    if (port >= 0x3F8 && port <= 0x3FF)
        serial_write(port - 0x3F8, v);
}

uint32_t port_read(unsigned port, unsigned size)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < size; i++)
        v |= (uint32_t)read8(port + i) << i * 8;
    return v;
}

void port_write(unsigned port, unsigned size, uint32_t value)
{
    for (unsigned i = 0; i < size; i++)
        write8(port + i, (uint8_t)(value >> i * 8));
}

void devices_init(void)
{
    pic[0].imr = pic[1].imr = 0xFF;
}

uint64_t devices_tick(int idle)
{
    /* Whole lines, or what there is when it waits or 10 ms have passed. */
    static uint64_t shown;
    if (out_size && (idle || now_ns() - shown > 10000000)) {
        flush();
        shown = now_ns();
    }
    serial_line();
    return pit_tick(idle);
}
