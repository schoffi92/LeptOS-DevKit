/*
 * reckeys - what each key types on each of LeptOS's keyboard layouts, asked
 * of LeptOS's own display server: ../keymaps.h, printed. Runs in the
 * simulator (leptrun), as root: mkkeymaps.sh.
 *
 * Every key is pressed alone, with Shift, with AltGr and with both. A dead
 * key types nothing until a space follows, which then gives its accent.
 */
#include <stdio.h>
#include <string.h>
#include <gfx.h>
#include <rat/window.h>
#include "../sys.h"

static struct gfx_window w;

static uint32_t typed(void)     /* the last character that arrived */
{
    uint32_t ch = 0;
    struct gfx_event ev;
    for (int ms = 15;; ms = 3) {
        gfx_wait_timeout(&w, &ev, ms);
        if (ev.type == GFX_EVENT_TIMEOUT) return ch;
        if (ev.type == WIN_EVENT_KEY && ev.key.pressed && ev.key.ch) ch = ev.key.ch;
    }
}
static void tap(int sc, int ext) { feed_key(sc, ext, 1); feed_key(sc, ext, 0); }

int main(void)
{
    static const char *const names[] = { "us", "uk", "de", "fr", "hu" };
    gfx_open(&w, 200, 100, "keys");
    gfx_show(&w);
    struct win_focus_request f = { WIN_FOCUS, w.id };
    struct win_focus_reply fr;
    sys_ask("display", &f, sizeof f, &fr, sizeof fr);
    typed();
    printf("/* Made by test/mkkeymaps.sh from LeptOS's display server: do not edit.\n"
           "   { scancode, level, dead, character }; level: 1 Shift, 2 AltGr. */\n");
    for (int l = 0; l < 5; l++) {
        struct win_input_request q = { .op = WIN_INPUT, .mouse_speed = 5 };
        struct win_input_reply r = { -99 };
        strcpy(q.layout, names[l]);
        sys_ask("display", &q, sizeof q, &r, sizeof r);
        if (r.status) { fprintf(stderr, "layout %s: %d\n", names[l], (int)r.status); return 1; }
        printf("static const struct keymap_entry keymap_%s[] = {\n", names[l]);
        int n = 0;
        for (int level = 0; level < 4; level++)
            for (int sc = 2; sc <= 0x56; sc++) {
                /* not Enter, Ctrl, Shift, Alt, Caps, F keys, the keypad */
                if (sc == 0x0E || sc == 0x0F || sc == 0x1C || sc == 0x1D || sc == 0x2A ||
                    (sc >= 0x36 && sc <= 0x55)) continue;
                if (level & 1) feed_key(0x2A, 0, 1);
                if (level & 2) feed_key(0x38, 1, 1);
                tap(sc, 0);
                if (level & 2) feed_key(0x38, 1, 0);
                if (level & 1) feed_key(0x2A, 0, 0);
                uint32_t ch = typed();
                int dead = 0;
                if (!ch) {
                    tap(0x39, 0);
                    ch = typed();
                    dead = ch != ' ' && ch != 0;
                    if (!dead) continue;
                }
                printf("%s{0x%02X,%d,%d,0x%X},", n % 6 ? " " : n ? "\n    " : "    ", sc, level, dead,
                       (unsigned)ch);
                n++;
            }
        printf("\n};\n");
    }
    return 0;
}
