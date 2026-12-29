/* SPDX-License-Identifier: MIT
 *
 * sacl_effect.h - what an effect for LeptOS SACL (SoftwareAudioCardLayer)
 * is: a shared library, effect.so, that gives SACL one struct sacl_effect.
 * It comes in a .saclfx file, alone or inside a pedal (.saclpedal).
 *
 * SACL calls an effect's functions one at a time, never two at once (but
 * see struct sacl_files).
 * process() runs while sound is playing: it must not allocate memory, open
 * files, print or wait. create() may take its time.
 *
 * This file, unlike the rest of SACL, is under the MIT license, so that an
 * effect can have any licence:
 *
 * Copyright (c) 2026 Istvan Schoffhauzer
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
#ifndef SACL_EFFECT_H
#define SACL_EFFECT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SACL_EFFECT_API 1

/* What kind of setting a parameter is. */
#define SACL_WHOLE    1u    /* whole numbers only */
#define SACL_SWITCH   2u    /* one of a few choices, named in `choices` */
#define SACL_TRIGGER  4u    /* a push button: setting it to 1 does it once */
#define SACL_OUTPUT   8u    /* the effect sets it (a meter, a light): get() */
#define SACL_FILE     16u   /* a sound file, given through `files`, not set().
                               max: the most of it that is used, in seconds */
#define SACL_SAVE     32u   /* a sound to save, taken through `files`: get()
                               is 1 when there is one. That it was recorded
                               and not saved, SACL knows by the names: "save2"
                               saves what the SACL_LIVE "slot2" recorded when
                               at its highest, or the SACL_FILE "file2" loaded */

#define SACL_TEXT     64u   /* words, through `text`, not set(). max: bytes */
#define SACL_LIVE    128u   /* not kept in a saved board: opening one must not
                               start it (recording, say) */

/* tail(): it goes on by itself (a loop, a test tone). */
#define SACL_FOREVER  0xffffffffu

struct sacl_param {
    const char *id;             /* for files and scripts: "slot1" */
    const char *name;           /* for people: "Slot 1" */
    const char *unit;           /* "dB", "s"... or "" */
    float min, max, def;
    uint32_t flags;
    const char *const *choices; /* SACL_SWITCH: names for min..max, or 0 */
};

#define SACL_CHANGED  0xffffffffu       /* save(): it is not the same sound now */

/* Sound files, for SACL_FILE and SACL_SAVE parameters. SACL reads the file, and gives its
   sound at the effect's rate and channels. So that nothing waits for a
   large one while sound plays, it goes in steps:

     load()     may take its time, and runs while process() does: it only
                makes something new, and changes nothing in fx. 0: no memory
     install()  between two process(): take it, at once or a little later.
                0: not now, or fx has changed too much since load() (SACL
                unloads it, and may load again)
     collect()  between two process(): something it no longer needs, for
                SACL to unload(), or 0

   What fx still has when it is destroyed, destroy() frees.

   To save, SACL calls save() between two process(), for a little at a time,
   with `from` going up from 0. It gives how many frames it put in `frames`:
   0 at the end, or if there is nothing to save. */
struct sacl_files {
    void *(*load)(void *fx, uint32_t param, const float *frames, uint32_t count);
    int (*install)(void *fx, uint32_t param, void *loaded);
    void *(*collect)(void *fx);
    void (*unload)(void *loaded);
    uint32_t (*save)(void *fx, uint32_t param, uint32_t from, float *frames, uint32_t count);
};

/* Words, for SACL_TEXT parameters: UTF-8. set() cuts what is too long. */
struct sacl_text {
    void (*set)(void *fx, uint32_t param, const char *words);
    const char *(*get)(void *fx, uint32_t param);
};

/* Sound that leaves by another way than process(): SACL gives it to audiod
   as a channel of its own, called name(), and writes it to the WAV file
   file(); either is 0 if it does not go there. (An effect does not do so
   itself: it must never wait. SACL writes files from another thread.)
   After each process() SACL asks for both and calls take(), and again,
   until it gives 0; it gives how many frames it put in `frames`. When
   file() is 0 or another one after that, the file is complete. SACL never
   writes over a file: it adds a number to the name. */
struct sacl_send {
    const char *(*name)(void *fx);
    const char *(*file)(void *fx);
    uint32_t (*take)(void *fx, float *frames, uint32_t count);
};

/* More than one input or output (up to 4 of each): then `process` of the
   effect is 0, and this one is called. sound[] has as many buffers as the
   greater of the two: the inputs are in the first `ins`, and the outputs
   go in the first `outs`. An input with nothing on it is silent. */
#define SACL_MAX_PORTS 4
struct sacl_ports {
    uint32_t ins, outs;
    void (*process)(void *fx, float *const *sound, uint32_t count);
};

struct sacl_effect {
    uint32_t api;               /* SACL_EFFECT_API */
    const char *id, *name;
    const struct sacl_param *params;
    uint32_t param_count;

    /* A new effect for sound at `rate` with 1 or 2 channels, every
       parameter at its `def`. 0: not enough memory, or it cannot. */
    void *(*create)(uint32_t rate, uint32_t channels);
    void (*destroy)(void *fx);

    /* set() clamps; get() gives what holds now, which the effect itself
       may have changed (a recording that ran out of room). */
    void (*set)(void *fx, uint32_t param, float value);
    float (*get)(void *fx, uint32_t param);

    /* Change `count` frames in place: interleaved, 1.0 is full scale. */
    void (*process)(void *fx, float *frames, uint32_t count);

    /* Both in frames, and may change after set(). Either may be 0 (the
       pointer): then it is none. */
    uint32_t (*latency)(void *fx);  /* how much later the sound comes out */
    uint32_t (*tail)(void *fx);     /* how long it still sounds if nothing
                                       comes in from now on: until then SACL
                                       keeps calling process() */

    /* 0: it has none. */
    const struct sacl_files *files;
    const struct sacl_text *text;
    const struct sacl_send *send;
    const struct sacl_ports *ports;     /* 0: one input, one output */
};

/* The one function effect.so exports. */
const struct sacl_effect *sacl_effect_entry(void);

#ifdef __cplusplus
}
#endif
#endif
