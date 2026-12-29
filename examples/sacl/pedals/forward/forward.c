/* SPDX-License-Identifier: GPL-2.0-only
 *
 * forward.c - what comes in goes to audiod as a channel of its own, to a
 * WAV file, or to both, for LeptOS SACL. The channel's name shows in the
 * volume mixer. The pedals after this one hear silence meanwhile, or the
 * same sound: "through".
 */
#include <stdlib.h>
#include <string.h>
#include "sacl_effect.h"

#define NAME_MAX_BYTES 15       /* audiod's AUDIO_NAME_MAX, less its end */
#define FILE_MAX_BYTES 255
#define DEFAULT_FILE   "Forward.wav"
#define DEFAULT_NAME   "SACL Forward"
#define FADE_MS        5
#define HOLD_MS        200      /* of sound, if SACL is late to take it */

enum { P_NAME, P_FILE, P_TO, P_FORWARD, P_THROUGH, P_SENDING, P_LOST, P_COUNT };
enum { TO_OUTPUT, TO_FILE, TO_BOTH };
static const char *const to[] = { "Output", "File", "Both" };
static const char *const off_on[] = { "Off", "On" };
static const char *const through[] = { "Silent", "Hear it too" };
static const char *const no_yes[] = { "No", "Yes" };
static const struct sacl_param params[P_COUNT] = {
    { "name", "Channel name", "", 0, NAME_MAX_BYTES, 0, SACL_TEXT, 0 },
    { "file", "File", "", 0, FILE_MAX_BYTES, 0, SACL_TEXT, 0 },
    { "to", "Send to", "", 0, 2, 0, SACL_SWITCH | SACL_WHOLE, to },
    { "forward", "Forward", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE | SACL_LIVE, off_on },
    { "through", "Next pedals", "", 0, 1, 0, SACL_SWITCH | SACL_WHOLE, through },
    { "sending", "Sending", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
    { "lost", "Sound lost", "", 0, 1, 0, SACL_OUTPUT | SACL_SWITCH, no_yes },
};

struct forward {
    uint32_t channels;
    int on, through, lost, to;
    float sent, passed, fade;   /* how much goes each way, 0..1 */
    float *ring;
    uint32_t size, at, held;    /* frames */
    char name[NAME_MAX_BYTES + 1];
    char file[FILE_MAX_BYTES + 1];
};

static void destroy(void *fx)
{
    struct forward *f = fx;
    if (!f) return;
    free(f->ring);
    free(f);
}

static void *create(uint32_t rate, uint32_t channels)
{
    if (rate < 4000 || rate > 192000 || channels < 1 || channels > 2) return 0;
    struct forward *f = calloc(1, sizeof *f);
    if (!f) return 0;
    f->channels = channels;
    f->size = rate * HOLD_MS / 1000;
    f->fade = 1000.0f / (FADE_MS * (float)rate);
    f->passed = 1;
    strcpy(f->name, DEFAULT_NAME);
    strcpy(f->file, DEFAULT_FILE);
    f->ring = calloc((size_t)f->size * channels, sizeof(float));
    if (!f->ring) { free(f); return 0; }
    return f;
}

static void set(void *fx, uint32_t param, float v)
{
    struct forward *f = fx;
    if (v != v) return;
    if (param == P_FORWARD) { f->on = v >= 0.5f; f->lost = 0; }
    if (param == P_TO) f->to = v < 0.5f ? TO_OUTPUT : v < 1.5f ? TO_FILE : TO_BOTH;
    if (param == P_THROUGH) f->through = v >= 0.5f;
}

static float get(void *fx, uint32_t param)
{
    const struct forward *f = fx;
    switch (param) {
    case P_FORWARD: return (float)f->on;
    case P_TO: return (float)f->to;
    case P_THROUGH: return (float)f->through;
    case P_SENDING: return (float)(f->sent > 0);
    case P_LOST: return (float)f->lost;
    }
    return 0;
}

static void set_text(void *fx, uint32_t param, const char *words)
{
    struct forward *f = fx;
    size_t n = 0, most = param == P_NAME ? NAME_MAX_BYTES : FILE_MAX_BYTES;
    char name[FILE_MAX_BYTES + 1];
    if ((param != P_NAME && param != P_FILE) || !words) return;
    while (*words == ' ') words++;
    for (; *words && n < most; words++)
        if ((unsigned char)*words >= ' ' && *words != 127) name[n++] = *words;
    /* Not half a letter: back to where the one that does not fit begins. */
    if (((unsigned char)*words & 0xc0) == 0x80) {
        while (n && ((unsigned char)name[n - 1] & 0xc0) == 0x80) n--;
        if (n) n--;
    }
    while (n && name[n - 1] == ' ') n--;
    name[n] = 0;
    if (param == P_NAME) strcpy(f->name, n ? name : DEFAULT_NAME);
    else strcpy(f->file, n ? name : DEFAULT_FILE);
}

static const char *get_text(void *fx, uint32_t param)
{
    const struct forward *f = fx;
    return param == P_NAME ? f->name : param == P_FILE ? f->file : "";
}

static const char *channel(void *fx)
{
    const struct forward *f = fx;
    return f->to == TO_FILE ? 0 : f->name;
}

/* While there is something for it: so each time it is on is one file. */
static const char *file(void *fx)
{
    const struct forward *f = fx;
    return f->to != TO_OUTPUT && (f->on || f->sent > 0 || f->held) ? f->file : 0;
}

static uint32_t take(void *fx, float *frames, uint32_t count)
{
    struct forward *f = fx;
    if (count > f->held) count = f->held;
    for (uint32_t i = 0; i < count; i++) {
        memcpy(frames + (size_t)i * f->channels, f->ring + (size_t)f->at * f->channels, f->channels * sizeof(float));
        if (++f->at == f->size) f->at = 0;
    }
    f->held -= count;
    return count;
}

static float toward(float now, float goal, float step)
{
    if (now < goal) return now + step < goal ? now + step : goal;
    return now - step > goal ? now - step : goal;
}

static void process(void *fx, float *frame, uint32_t count)
{
    struct forward *f = fx;
    for (; count; count--, frame += f->channels) {
        f->sent = toward(f->sent, (float)f->on, f->fade);
        f->passed = toward(f->passed, (float)(!f->on || f->through), f->fade);
        if (f->sent > 0) {
            if (f->held == f->size) {
                f->lost = 1;
            } else {
                float *held = f->ring + (size_t)((f->at + f->held++) % f->size) * f->channels;
                for (uint32_t c = 0; c < f->channels; c++) held[c] = frame[c] * f->sent;
            }
        }
        if (f->passed < 1) for (uint32_t c = 0; c < f->channels; c++) frame[c] *= f->passed;
    }
}

const struct sacl_effect *sacl_effect_entry(void)
{
    static const struct sacl_text text = { set_text, get_text };
    static const struct sacl_send send = { channel, file, take };
    static const struct sacl_effect forward = {
        SACL_EFFECT_API, "forward", "Forward", params, P_COUNT,
        create, destroy, set, get, process, 0, 0, 0, &text, &send, 0,
    };
    return &forward;
}
