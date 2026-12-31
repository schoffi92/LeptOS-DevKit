/* leptos.c - what LeptOS has not, for Jackdaw.
 *
 * - Named semaphores: Jackdaw's are between its own threads only, so unnamed
 *   ones do. All of it is compiled with -Dsem_open=jackdaw_sem_open ...
 * - getpagesize.
 * - MIDI devices: midi/portmidi.c.
 * - The link to Pure Data (src/pure_data.c), which is not on LeptOS and needs
 *   shared memory between programs. */
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>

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

int pd_jackdaw_shm_init(void) { return -1; }
void pd_signal_termination_of_jackdaw(void) {}
void *pd_jackdaw_record_on_thread(void *conn) { (void)conn; return NULL; }
