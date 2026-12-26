/* audiod_standin.c - libgfx's <audio.h> client calls, on Linux, for the
 * host tests (run_host_tests.sh): the same ring as LeptOS's audiod shares
 * (<rat/audio.h>), drained by a thread at the stream's rate in steps of
 * 10 ms, as a sound card would take it. What it takes goes to the file
 * $AUDIOD_OUT (16-bit samples, interleaved), and at audio_close a line
 * "rate channels frames underruns name" to $AUDIOD_OUT.info. An underrun
 * is a step that found fewer frames than it wanted once playing started.
 *
 * AUDIOD_ABSENT=1: no audiod (audio_open and audio_peek_info fail).
 * AUDIOD_RING=n: the ring's size in frames (default 8192).
 */
#define _GNU_SOURCE
#include <audio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define E_NOENT (-2)

struct standin {
    pthread_t thread;
    atomic_int stop;
    FILE *out;
    char name[AUDIO_NAME_MAX];
    uint64_t taken, underruns;
    int started;
};
static struct standin *streams[AUDIO_STREAMS_MAX];

static void *drain(void *arg)
{
    struct audio_stream *s = arg;
    struct audio_ring *r = s->ring;
    struct standin *st = streams[s->id];
    uint32_t step = r->rate / 100;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    while (!atomic_load(&st->stop)) {
        next.tv_nsec += 10000000;
        if (next.tv_nsec >= 1000000000) { next.tv_nsec -= 1000000000; next.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        uint64_t w = __atomic_load_n(&r->write_pos, __ATOMIC_ACQUIRE);
        uint64_t rd = r->read_pos;
        uint64_t avail = w - rd, n = avail < step ? avail : step;
        if (n > 0)
            st->started = 1;
        if (st->started && n < step)
            st->underruns++;
        for (uint64_t i = 0; i < n; i++) {
            uint64_t slot = (rd + i) & (r->frames - 1);
            fwrite(&r->data[slot * r->channels], sizeof(int16_t), r->channels, st->out);
        }
        st->taken += n;
        __atomic_store_n(&r->read_pos, rd + n, __ATOMIC_RELEASE);
    }
    return NULL;
}

int audio_peek_info(struct audio_info *out)
{
    if (getenv("AUDIOD_ABSENT"))
        return E_NOENT;
    memset(out, 0, sizeof *out);
    strcpy(out->device, "standin");
    out->rate = 48000;
    out->master_volume = AUDIO_VOLUME_UNITY;
    return 0;
}

int audio_open(struct audio_stream *s, uint32_t rate, uint32_t channels, const char *name)
{
    if (getenv("AUDIOD_ABSENT"))
        return E_NOENT;
    if (rate < AUDIO_RATE_MIN || rate > AUDIO_RATE_MAX || channels < 1 || channels > 2)
        return -22;
    uint32_t id = 0;
    while (id < AUDIO_STREAMS_MAX && streams[id])
        id++;
    if (id == AUDIO_STREAMS_MAX)
        return -28;
    uint32_t frames = getenv("AUDIOD_RING") ? (uint32_t)atoi(getenv("AUDIOD_RING")) : 8192;
    struct audio_ring *r = calloc(1, sizeof *r + (size_t)frames * channels * sizeof(int16_t));
    r->frames = frames;
    r->channels = channels;
    r->rate = rate;
    struct standin *st = calloc(1, sizeof *st);
    const char *path = getenv("AUDIOD_OUT");
    st->out = fopen(path ? path : "/dev/null", "wb");
    snprintf(st->name, sizeof st->name, "%s", name);
    streams[id] = st;
    s->server = getpid();
    s->id = id;
    s->frames = frames;
    s->channels = channels;
    s->ring = r;
    pthread_create(&st->thread, NULL, drain, s);
    return 0;
}

uint32_t audio_space(const struct audio_stream *s)
{
    struct audio_ring *r = s->ring;
    uint64_t used = r->write_pos - __atomic_load_n(&r->read_pos, __ATOMIC_ACQUIRE);
    return r->frames - (uint32_t)used;
}

int64_t audio_write(struct audio_stream *s, const int16_t *frames, uint32_t count)
{
    struct audio_ring *r = s->ring;
    for (uint32_t done = 0; done < count; ) {
        uint32_t space = audio_space(s);
        if (space == 0) {
            usleep(1000);
            continue;
        }
        uint32_t n = count - done < space ? count - done : space;
        for (uint32_t i = 0; i < n; i++) {
            uint64_t slot = (r->write_pos + i) & (r->frames - 1);
            memcpy(&r->data[slot * r->channels], &frames[(size_t)(done + i) * r->channels],
                   r->channels * sizeof(int16_t));
        }
        __atomic_store_n(&r->write_pos, r->write_pos + n, __ATOMIC_RELEASE);
        done += n;
    }
    return count;
}

int audio_close(struct audio_stream *s)
{
    struct standin *st = streams[s->id];
    atomic_store(&st->stop, 1);
    pthread_join(st->thread, NULL);
    fclose(st->out);
    const char *path = getenv("AUDIOD_OUT");
    if (path) {
        char info[4096];
        snprintf(info, sizeof info, "%s.info", path);
        FILE *f = fopen(info, "w");
        fprintf(f, "%u %u %llu %llu %s\n", s->ring->rate, s->channels,
                (unsigned long long)st->taken, (unsigned long long)st->underruns, st->name);
        fclose(f);
    }
    free(s->ring);
    free(st);
    streams[s->id] = NULL;
    return 0;
}
