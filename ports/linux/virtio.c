/* virtio.c: see virtio.h. The guest is not trusted: every address it gives
   is checked, and a queue that makes no sense stops its device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "guest.h"
#include "virtio.h"

#define DEVICES_MAX 8
#define BAR_SIZE    64
#define STACK       (128 * 1024)

/* The legacy registers, from the BAR. */
enum { OFFERED = 0, ACCEPTED = 4, PAGE = 8, SIZE = 12, SELECT = 14, NOTIFY = 16, STATUS = 18, ISR = 19, CONFIG = 20 };
#define NEEDS_RESET 0x40
#define INDIRECT    (1u << 28)

struct descriptor { uint64_t address; uint32_t size; uint16_t flags, next; };
enum { MORE = 1, WRITES = 2, TABLE = 4 };
struct available { uint16_t flags, index, ring[QUEUE_SIZE]; };
struct used { uint16_t flags, index; struct { uint32_t id, size; } ring[QUEUE_SIZE]; };

#define USED_AT  ((sizeof(struct descriptor) * QUEUE_SIZE + sizeof(struct available) + 2 + 4095) & ~(size_t)4095)
#define ALL_SIZE (USED_AT + sizeof(struct used) + 2)

static uint8_t *ram;
static uint64_t ram_size;
static struct device *device[DEVICES_MAX];
static int devices;
static uint32_t address_port;

void virtio_memory(uint8_t *r, uint64_t size) { ram = r; ram_size = size; }

static void *in_ram(uint64_t at, uint64_t size)
{
    return at < ram_size && size <= ram_size - at ? ram + at : NULL;
}

/* ---- Queues --------------------------------------------------------------------- */

static uint8_t *area(const struct device *d, int q)
{
    return d->queue[q].page ? in_ram((uint64_t)d->queue[q].page << 12, ALL_SIZE) : NULL;
}

static uint16_t load16(const uint16_t *p) { return __atomic_load_n(p, __ATOMIC_ACQUIRE); }

static void broken(struct device *d, const char *why)
{
    if (!(d->status & NEEDS_RESET)) fprintf(stderr, "linux: the guest's %s driver: %s\r\n", d->name, why);
    d->status |= NEEDS_RESET;
}

int queue_any(struct device *d, int q)
{
    uint8_t *a = area(d, q);
    if (!a || d->status & NEEDS_RESET) return 0;
    struct available *v = (struct available *)(a + sizeof(struct descriptor) * QUEUE_SIZE);
    return load16(&v->index) != d->queue[q].next;
}

int queue_take(struct device *d, int q, struct request *r)
{
    if (!queue_any(d, q)) return 0;
    uint8_t *a = area(d, q);
    struct descriptor *table = (struct descriptor *)a;
    struct available *v = (struct available *)(a + sizeof(struct descriptor) * QUEUE_SIZE);
    uint32_t count = QUEUE_SIZE, looked = 0;
    uint16_t i = load16(&v->ring[d->queue[q].next % QUEUE_SIZE]);
    d->queue[q].next++;
    r->head = i;
    r->in_count = r->out_count = 0;
    int indirect = 0;
    for (;;) {
        if (i >= count || ++looked > QUEUE_SIZE) { broken(d, "a request without an end"); return 0; }
        struct descriptor e = table[i];             /* (a copy: the guest may change it) */
        if (e.flags & TABLE) {
            if (indirect || e.size % sizeof e || !e.size || e.size / sizeof e > QUEUE_SIZE ||
                !(table = in_ram(e.address, e.size))) { broken(d, "a bad table"); return 0; }
            count = e.size / sizeof e;
            i = 0;
            indirect = 1;
            continue;
        }
        int n = r->out_count + r->in_count;
        uint8_t *at = in_ram(e.address, e.size);
        if (!at || n == SEGS_MAX || (r->in_count && !(e.flags & WRITES))) { broken(d, "a bad request"); return 0; }
        r->segs[n] = (struct seg){ at, e.size };
        if (e.flags & WRITES) r->in_count++; else r->out_count++;
        if (!(e.flags & MORE)) return 1;
        i = e.next;
    }
}

void queue_done(struct device *d, int q, const struct request *r, uint32_t written)
{
    uint8_t *a = area(d, q);
    if (!a) return;
    struct used *u = (struct used *)(a + USED_AT);
    uint16_t at = u->index;
    u->ring[at % QUEUE_SIZE].id = r->head;
    u->ring[at % QUEUE_SIZE].size = written;
    __atomic_store_n(&u->index, (uint16_t)(at + 1), __ATOMIC_RELEASE);
}

void device_interrupt(struct device *d)
{
    __atomic_store_n(&d->isr, 1, __ATOMIC_SEQ_CST);
    machine_wake();
}

static size_t copy(const struct seg *s, int count, size_t skip, uint8_t *p, size_t n, int to_guest)
{
    size_t did = 0;
    for (int i = 0; i < count && did < n; i++) {
        if (skip >= s[i].size) { skip -= s[i].size; continue; }
        size_t k = s[i].size - skip < n - did ? s[i].size - skip : n - did;
        if (to_guest) memcpy(s[i].at + skip, p + did, k); else memcpy(p + did, s[i].at + skip, k);
        did += k;
        skip = 0;
    }
    return did;
}
size_t request_read(const struct request *r, size_t skip, void *to, size_t n) { return copy(r->segs, r->out_count, skip, to, n, 0); }
size_t request_write(const struct request *r, size_t skip, const void *from, size_t n)
{
    return copy(r->segs + r->out_count, r->in_count, skip, (uint8_t *)from, n, 1);
}
static size_t sum(const struct seg *s, int n) { size_t t = 0; while (n--) t += s++->size; return t; }
size_t request_out_size(const struct request *r) { return sum(r->segs, r->out_count); }
size_t request_in_size(const struct request *r) { return sum(r->segs + r->out_count, r->in_count); }

/* ---- Devices ----------------------------------------------------------------------- */

static void *device_thread(void *arg)
{
    struct device *d = arg;
    for (;;) {
        pthread_mutex_lock(&d->bell);
        while (!d->rung) pthread_cond_wait(&d->ring, &d->bell);
        d->rung = 0;
        pthread_mutex_unlock(&d->bell);
        pthread_mutex_lock(&d->lock);
        d->work(d);
        pthread_mutex_unlock(&d->lock);
    }
    return NULL;
}

void device_prod(struct device *d)
{
    pthread_mutex_lock(&d->bell);
    d->rung = 1;
    pthread_cond_signal(&d->ring);
    pthread_mutex_unlock(&d->bell);
}

int device_add(struct device *d)
{
    static const uint8_t irqs[] = { 10, 11, 5, 9 };
    pthread_t t;
    pthread_attr_t a;
    if (devices == DEVICES_MAX) return -1;
    d->irq = irqs[devices % 4];
    d->bar = 0xC000 + (uint32_t)devices * BAR_SIZE;
    d->features |= INDIRECT;
    pthread_mutex_init(&d->lock, NULL);
    pthread_mutex_init(&d->bell, NULL);
    pthread_cond_init(&d->ring, NULL);
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    if (pthread_create(&t, &a, device_thread, d) != 0) return -1;
    pthread_attr_destroy(&a);
    device[devices++] = d;
    return 0;
}

static void device_reset(struct device *d)
{
    pthread_mutex_lock(&d->lock);
    memset(d->queue, 0, sizeof d->queue);
    d->status = 0;
    d->accepted = 0;
    d->selected = 0;
    __atomic_store_n(&d->isr, 0, __ATOMIC_SEQ_CST);
    if (d->reset) d->reset(d);
    pthread_mutex_unlock(&d->lock);
}

static uint32_t registers_read(struct device *d, unsigned at, unsigned size)
{
    switch (at) {
    case OFFERED:  return d->features;
    case ACCEPTED: return d->accepted;
    case PAGE:     return d->selected < d->queues ? d->queue[d->selected].page : 0;
    case SIZE:     return d->selected < d->queues ? QUEUE_SIZE : 0;
    case SELECT:   return d->selected;
    case STATUS:   return d->status;
    case ISR:      return (uint32_t)__atomic_exchange_n(&d->isr, 0, __ATOMIC_SEQ_CST);
    }
    uint32_t v = 0;
    if (at >= CONFIG && at - CONFIG + size <= d->config_size) memcpy(&v, (const uint8_t *)d->config + at - CONFIG, size);
    return v;
}

static void registers_write(struct device *d, unsigned at, uint32_t v)
{
    switch (at) {
    case ACCEPTED: d->accepted = v & d->features; break;
    case PAGE:
        if (d->selected < d->queues) {
            pthread_mutex_lock(&d->lock);
            d->queue[d->selected] = (struct queue){ v, 0 };
            pthread_mutex_unlock(&d->lock);
        }
        break;
    case SELECT: d->selected = (uint16_t)v; break;
    case NOTIFY: device_prod(d); break;
    case STATUS:
        if (!(v & 0xFF)) device_reset(d);
        else {
            d->status = (uint8_t)(v | (d->status & NEEDS_RESET));
            if (v & 4) device_prod(d);
        }
        break;
    }
}

/* ---- PCI: one bus, a host bridge and the devices after it ----------------------------- */

static uint32_t config_read(int slot, unsigned reg)
{
    if (slot > devices) return ~0u;
    if (slot == 0) return reg == 0 ? 0x12371AF4 : reg == 8 ? 0x06000000 : 0;      /* a bridge that does nothing */
    const struct device *d = device[slot - 1];
    switch (reg) {
    case 0x00: return (uint32_t)(0x1000 + (d->virtio_id == 1 ? 0 : d->virtio_id == 2 ? 1 : d->virtio_id == 3 ? 3 :
                                  d->virtio_id == 4 ? 5 : 9)) << 16 | 0x1AF4;
    case 0x04: return d->command & 0x7;
    case 0x08: return d->class_code << 8;           /* revision 0: legacy */
    case 0x10: return d->bar | 1;
    case 0x2C: return (uint32_t)d->virtio_id << 16 | 0x1AF4;
    case 0x3C: return 1u << 8 | d->irq;             /* pin A */
    }
    return 0;
}

static void config_write(int slot, unsigned reg, uint32_t v)
{
    if (slot < 1 || slot > devices) return;
    struct device *d = device[slot - 1];
    if (reg == 0x04) d->command = v;
    if (reg == 0x10) d->bar = v & 0xFFFF & ~(BAR_SIZE - 1u);
}

static struct device *at_port(unsigned port)
{
    for (int i = 0; i < devices; i++)
        if (device[i]->command & 1 && port - device[i]->bar < BAR_SIZE) return device[i];
    return NULL;
}

int pci_port(unsigned port) { return (port >= 0xCF8 && port <= 0xCFF) || at_port(port) != NULL; }

/* The configuration register the guest chose: -1 none there. */
static int chosen(unsigned *reg)
{
    if (!(address_port >> 31) || (address_port >> 16 & 0xFF) || (address_port >> 8 & 7)) return -1;
    *reg = address_port & 0xFC;
    return (int)(address_port >> 11 & 31);
}

uint32_t pci_read(unsigned port, unsigned size)
{
    unsigned reg;
    uint32_t mask = size == 1 ? 0xFF : size == 2 ? 0xFFFF : ~0u;
    if (port == 0xCF8 && size == 4) return address_port;
    if (port < 0xCFC) return mask;
    if (port <= 0xCFF) {
        int slot = chosen(&reg);
        return slot < 0 ? mask : config_read(slot, reg) >> ((port & 3) * 8) & mask;
    }
    struct device *d = at_port(port);
    return registers_read(d, port - d->bar, size) & mask;
}

void pci_write(unsigned port, unsigned size, uint32_t v)
{
    unsigned reg;
    if (port == 0xCF8 && size == 4) { address_port = v; return; }
    if (port < 0xCFC) return;
    if (port <= 0xCFF) {
        int slot = chosen(&reg), shift = (int)(port & 3) * 8;
        if (slot < 0) return;
        uint32_t mask = (size == 1 ? 0xFFu : size == 2 ? 0xFFFFu : ~0u) << shift;
        config_write(slot, reg, (config_read(slot, reg) & ~mask) | (v << shift & mask));
        return;
    }
    struct device *d = at_port(port);
    registers_write(d, port - d->bar, v);
}

uint32_t pci_lines(void)
{
    uint32_t up = 0;
    for (int i = 0; i < devices; i++)
        if (__atomic_load_n(&device[i]->isr, __ATOMIC_SEQ_CST)) up |= 1u << device[i]->irq;
    return up;
}
