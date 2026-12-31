/*
 * virtio.h: the guest's disk, network and so on, as Linux's virtio drivers
 * know them ("legacy" virtio 0.9.5 over PCI). Everything goes through I/O
 * ports: the processor tells the host all about a port that is used, and
 * nothing need be read from the guest's instructions.
 *
 * Each device has a thread of its own for the work, so the guest runs on
 * while a disk or a terminal is slow.
 */
#ifndef VIRTIO_H
#define VIRTIO_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#define PCI_IRQS   (1u << 5 | 1u << 9 | 1u << 10 | 1u << 11)
#define QUEUE_SIZE 256
#define QUEUES_MAX 6
#define SEGS_MAX   130          /* pieces of one request */

struct queue {
    uint32_t page;              /* where the guest put it; 0: not yet */
    uint16_t next;              /* the next request to take */
};

/* A request: the guest's memory, first what it gives, then what it wants. */
struct seg { uint8_t *at; uint32_t size; };
struct request {
    uint16_t head;
    int in_count, out_count;    /* in: to write; out: to read (first in segs) */
    struct seg segs[SEGS_MAX];
};

struct device {
    const char *name;
    uint16_t virtio_id;         /* 1 network, 2 disk, 3 console, 4 random, 9 files */
    uint32_t class_code;
    uint32_t features;          /* offered */
    int queues;
    const void *config;         /* its own registers, read-only */
    size_t config_size;
    void (*work)(struct device *d);         /* in its thread, after each ring or prod */
    void (*reset)(struct device *d);        /* the guest starts it anew (NULL: nothing to do) */

    /* virtio.c's: */
    uint32_t accepted;
    uint8_t status, irq;
    uint16_t selected;
    uint32_t bar;
    int isr;                    /* atomic */
    uint32_t command;
    struct queue queue[QUEUES_MAX];
    pthread_mutex_t lock;       /* the queues: held while work() runs */
    pthread_mutex_t bell;       /* `rung` only: never held for long */
    pthread_cond_t ring;
    int rung;
};

void virtio_memory(uint8_t *ram, uint64_t size);
int device_add(struct device *d);           /* 0, or -1 */
void device_prod(struct device *d);         /* have its work() called */

/* For work(). The next request: 1; 0: none. A broken one ends the device. */
int queue_take(struct device *d, int q, struct request *r);
int queue_any(struct device *d, int q);     /* is there one? */
/* It is done, `written` bytes were put into it. */
void queue_done(struct device *d, int q, const struct request *r, uint32_t written);
void device_interrupt(struct device *d);    /* after some queue_done */

/* Copy between a buffer and a request's pieces, from byte `skip` on: how many. */
size_t request_read(const struct request *r, size_t skip, void *to, size_t n);
size_t request_write(const struct request *r, size_t skip, const void *from, size_t n);
size_t request_in_size(const struct request *r);
size_t request_out_size(const struct request *r);

/* For pc.c */
int pci_port(unsigned port);
uint32_t pci_read(unsigned port, unsigned size);
void pci_write(unsigned port, unsigned size, uint32_t value);
uint32_t pci_lines(void);       /* interrupt lines that are up */

#endif
