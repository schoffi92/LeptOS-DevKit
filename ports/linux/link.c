/* link.c: see link.h. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "link.h"
#include "virtio.h"

/* ---- To and from the agent --------------------------------------------------------- */

#define F_MULTIPORT 2u
enum { TO_GUEST, FROM_GUEST, CONTROL_TO, CONTROL_FROM };        /* the queues */
enum { DEVICE_READY, PORT_ADD, PORT_REMOVE, PORT_READY, CONSOLE_PORT, RESIZE, PORT_OPEN, PORT_NAME };

struct control { uint32_t port; uint16_t event, value; };

static struct { uint16_t columns, rows; uint32_t ports, emergency; } registers = { 0, 0, 1, 0 };
static void work(struct device *d);
static void reset(struct device *d);
static struct device port = {
    .name = "console", .virtio_id = 3, .class_code = 0x078000, .queues = 4, .work = work, .reset = reset,
    .features = F_MULTIPORT, .config = &registers, .config_size = sizeof registers,
};

static void (*on_received)(const void *, size_t);
static struct control say[8];           /* to be said */
static int says;
static int is_open;

static pthread_mutex_t out_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char *out;              /* for the guest */
static size_t out_at, out_end, out_room;

static void reset(struct device *d) { (void)d; says = is_open = 0; }

static void answer(uint16_t event, uint16_t value) { if (says < 8) say[says++] = (struct control){ 0, event, value }; }

static void work(struct device *d)
{
    static struct request r;
    static unsigned char buffer[32768];
    int any = 0;
    struct control c;
    while (queue_take(d, CONTROL_FROM, &r)) {
        if (request_read(&r, 0, &c, sizeof c) == sizeof c) {
            if (c.event == DEVICE_READY && c.value) answer(PORT_ADD, 1);
            else if (c.event == PORT_READY && c.value) answer(PORT_OPEN, 1);
            else if (c.event == PORT_OPEN) is_open = c.value;
        }
        queue_done(d, CONTROL_FROM, &r, 0);
        any = 1;
    }
    while (says && queue_take(d, CONTROL_TO, &r)) {
        queue_done(d, CONTROL_TO, &r, (uint32_t)request_write(&r, 0, &say[0], sizeof *say));
        memmove(say, say + 1, (size_t)--says * sizeof *say);
        any = 1;
    }
    while (queue_take(d, FROM_GUEST, &r)) {
        size_t at = 0, n;
        while ((n = request_read(&r, at, buffer, sizeof buffer)) > 0) {
            on_received(buffer, n);
            at += n;
        }
        queue_done(d, FROM_GUEST, &r, 0);
        any = 1;
    }
    pthread_mutex_lock(&out_lock);
    while (is_open && out_at < out_end && queue_take(d, TO_GUEST, &r)) {
        size_t n = request_write(&r, 0, out + out_at, out_end - out_at);
        out_at += n;
        queue_done(d, TO_GUEST, &r, (uint32_t)n);
        any = 1;
    }
    if (out_at == out_end) out_at = out_end = 0;
    pthread_mutex_unlock(&out_lock);
    if (any) device_interrupt(d);
}

int link_send(const void *p, size_t n)
{
    pthread_mutex_lock(&out_lock);
    if (out_end + n > out_room) {
        memmove(out, out + out_at, out_end - out_at);
        out_end -= out_at;
        out_at = 0;
        if (out_end + n > out_room) {
            size_t room = (out_end + n) * 2;
            unsigned char *more = realloc(out, room);
            if (!more) { pthread_mutex_unlock(&out_lock); return -1; }
            out = more;
            out_room = room;
        }
    }
    memcpy(out + out_end, p, n);
    out_end += n;
    pthread_mutex_unlock(&out_lock);
    device_prod(&port);
    return 0;
}

struct device *link_device(void (*received)(const void *, size_t))
{
    on_received = received;
    return &port;
}

/* ---- Random numbers -------------------------------------------------------------------- */

static void random_work(struct device *d)
{
    static struct request r;
    unsigned char b[256];
    int any = 0;
    while (queue_take(d, 0, &r)) {
        size_t want = request_in_size(&r), n = 0;
        if (want > sizeof b) want = sizeof b;           /* (Linux asks for more when it needs more) */
        if (getentropy(b, want) == 0) n = request_write(&r, 0, b, want);
        queue_done(d, 0, &r, (uint32_t)n);
        any = 1;
    }
    memset(b, 0, sizeof b);
    if (any) device_interrupt(d);
}

struct device *random_device(void)
{
    static struct device d = { .name = "random", .virtio_id = 4, .class_code = 0x100000, .queues = 1, .work = random_work };
    return &d;
}
