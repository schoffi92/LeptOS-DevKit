/* leptos.c - what LeptOS has not, for Jackdaw.
 *
 * - Named semaphores: Jackdaw's are between its own threads only, so unnamed
 *   ones do. All of it is compiled with -Dsem_open=jackdaw_sem_open ...
 * - getpagesize.
 * - MIDI devices: none (midi/portmidi.h).
 * - The link to Pure Data (src/pure_data.c), which is not on LeptOS and needs
 *   shared memory between programs. */
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <time.h>
#include "portmidi.h"
#include "porttime.h"

sem_t *sem_open(const char *name, int flags, ...) {
    unsigned value = 0;
    (void)name;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        (void)va_arg(ap, int);              /* the mode */
        value = va_arg(ap, unsigned);
        va_end(ap);
    }
    sem_t *s = malloc(sizeof *s);
    if (!s) return SEM_FAILED;
    if (sem_init(s, 0, value)) { free(s); return SEM_FAILED; }
    return s;
}

int sem_close(sem_t *s) {
    int r = sem_destroy(s);
    free(s);
    return r;
}

int sem_unlink(const char *name) { (void)name; return 0; }

int getpagesize(void) { return 4096; }

PtTimestamp Pt_Time(void) {
    static struct timespec first;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (!first.tv_sec) first = t;
    return (PtTimestamp)((t.tv_sec - first.tv_sec) * 1000 + (t.tv_nsec - first.tv_nsec) / 1000000);
}

PmError Pm_Initialize(void) { Pt_Time(); return pmNoError; }
PmError Pm_Terminate(void) { return pmNoError; }
int Pm_CountDevices(void) { return 0; }
const PmDeviceInfo *Pm_GetDeviceInfo(PmDeviceID id) { (void)id; return NULL; }
const char *Pm_GetErrorText(PmError e) { return e == pmNoError ? "" : "no MIDI devices on LeptOS"; }
PmError Pm_OpenInput(PmStream **s, PmDeviceID d, void *a, int32_t n, PmTimeProcPtr t, void *i) {
    (void)d; (void)a; (void)n; (void)t; (void)i; *s = NULL; return pmInvalidDeviceId;
}
PmError Pm_OpenOutput(PmStream **s, PmDeviceID d, void *a, int32_t n, PmTimeProcPtr t, void *i, int32_t l) {
    (void)l; return Pm_OpenInput(s, d, a, n, t, i);
}
PmError Pm_Close(PmStream *s) { (void)s; return pmNoError; }
int Pm_Read(PmStream *s, PmEvent *e, int32_t n) { (void)s; (void)e; (void)n; return 0; }
PmError Pm_Write(PmStream *s, PmEvent *e, int32_t n) { (void)s; (void)e; (void)n; return pmNoError; }

int pd_jackdaw_shm_init(void) { return -1; }
void pd_signal_termination_of_jackdaw(void) {}
void *pd_jackdaw_record_on_thread(void *conn) { (void)conn; return NULL; }
