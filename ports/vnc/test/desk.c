/*
 * desk - the other side of the VNC tests, inside the simulated LeptOS: a
 * desktop (so somebody is at the screen) with a window on it that writes
 * down every key and mouse event it gets, and does what /tmp/desk.cmd says.
 *
 *   desk            the desktop, as jack
 *   desk prompt     as root: LeptOS's password prompt; prints the answer
 *
 * Events go to /tmp/desk.log, a line each:
 *   key SCANCODE EXTENDED PRESSED CHAR      mouse KIND X Y BUTTONS WHEEL
 * with X, Y on the screen. Commands, a line each, answered in the log:
 *   fill RRGGBB | rect X Y W H RRGGBB | layout NAME LEFTHANDED | mode W H |
 *   art | clipset TEXT | clipget | mark TEXT | quit
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <gfx.h>
#include <rat/window.h>
#include "../sys.h"

static struct gfx_window desk, w;
static FILE *lg;

static void command(char *line)
{
    int a, b, c, d;
    unsigned rgb;
    char name[16];
    if (sscanf(line, "fill %x", &rgb) == 1) { gfx_fill(&w, 0, 0, w.width, w.height, rgb); gfx_show(&w); }
    else if (sscanf(line, "rect %d %d %d %d %x", &a, &b, &c, &d, &rgb) == 5) { gfx_fill(&w, a, b, c, d, rgb); gfx_show(&w); }
    else if (strcmp(line, "art") == 0) {        /* something of everything */
        unsigned r = 1;
        for (int y = 0; y < w.height; y++)
            for (int x = 0; x < w.width; x++) {
                r = r * 1103515245 + 12345;
                w.pixels[y * w.width + x] = x < 130 ? (unsigned)(y * 255 / w.height) << 16 | (unsigned)(x * 255 / 130) << 8 | 0x40
                    : x < 200 ? (r >> 8 & 0xFFFFFF) : x < 300 ? ((x ^ y) & 4 ? 0xFFFFFF : 0x202020)
                    : (unsigned)(x / 9 * 7919 + y / 7 * 104729) * 2654435761u >> 8;
            }
        gfx_damage(&w, 0, 0, w.width, w.height);
        gfx_show(&w);
    } else if (sscanf(line, "layout %15s %d", name, &a) == 2) {
        struct win_input_request q = { .op = WIN_INPUT, .mouse_speed = 5, .left_handed = a };
        struct win_input_reply r = { -99 };
        mkdir("/home/jack/.config", 0755);
        FILE *f = fopen("/home/jack/.config/input", "w");
        if (f) { fprintf(f, "layout=%s\nmouse_speed=5\nleft_handed=%d\n", name, a); fclose(f); }
        snprintf(q.layout, sizeof q.layout, "%.7s", name);
        sys_ask("display", &q, sizeof q, &r, sizeof r);
        fprintf(lg, "layout %d %d\n", f != NULL, (int)r.status);
    } else if (sscanf(line, "mode %d %d", &a, &b) == 2) {
        struct win_set_mode_request q = { WIN_SET_MODE, a, b };
        struct win_set_mode_reply r = { -99, 0, 0 };
        sys_ask("display", &q, sizeof q, &r, sizeof r);
        fprintf(lg, "mode %d %dx%d\n", (int)r.status, (int)r.width, (int)r.height);
    } else if (strncmp(line, "clipset ", 8) == 0) fprintf(lg, "clipset %d\n", clip_set(line + 8, strlen(line + 8)));
    else if (strcmp(line, "clipget") == 0) { char t[CLIP_MAX + 1]; int n = clip_get(t); fprintf(lg, "clip %d %s\n", n, t); }
    else if (strncmp(line, "mark ", 5) == 0) fprintf(lg, "%s\n", line);
    else if (strcmp(line, "quit") == 0) exit(0);
    else fprintf(lg, "? %s\n", line);
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        struct win_prompt_request q = { .op = WIN_PROMPT, .title = "Password for jack", .lines = { "a test" } };
        struct win_prompt_reply r = { -99, "" };
        sys_ask("display", &q, sizeof q, &r, sizeof r);
        FILE *f = fopen("/tmp/prompt.log", "w");
        fprintf(f, "prompt %d %s\n", (int)r.status, r.input);
        fclose(f);
        return 0;
    }
    lg = fopen("/tmp/desk.log", "w");
    setvbuf(lg, NULL, _IOLBF, 0);
    if (gfx_open_desktop(&desk, "desk") != 0) { fprintf(lg, "no desktop\n"); return 1; }
    gfx_fill(&desk, 0, 0, desk.width, desk.height, 0x305070);
    gfx_show(&desk);
    gfx_open_at(&w, 100, 100, 400, 300, "events");
    gfx_fill(&w, 0, 0, 400, 300, 0x102030);
    gfx_show(&w);
    struct win_focus_request f = { WIN_FOCUS, w.id };
    struct win_focus_reply fr;
    sys_ask("display", &f, sizeof f, &fr, sizeof fr);
    fprintf(lg, "ready %d %d %d %d\n", w.x, w.y, w.width, w.height);
    long done = 0;
    for (;;) {
        struct gfx_event ev;
        gfx_wait_timeout(&w, &ev, 15);
        if (ev.type == WIN_EVENT_KEY)
            fprintf(lg, "key %02X %d %d %X\n", ev.key.scancode, ev.key.extended, ev.key.pressed, (unsigned)ev.key.ch);
        else if (ev.type == WIN_EVENT_MOUSE)
            fprintf(lg, "mouse %d %d %d %d %d\n", ev.kind, w.x + ev.x, w.y + ev.y, ev.buttons,
                    ev.kind == WIN_MOUSE_WHEEL ? ev.wheel : 0);
        else if (ev.type == GFX_EVENT_TIMEOUT) {
            FILE *c = fopen("/tmp/desk.cmd", "r");
            char line[600];
            if (!c) continue;
            fseek(c, done, SEEK_SET);
            while (fgets(line, sizeof line, c)) {
                char *nl = strchr(line, '\n');
                if (!nl) break;                 /* half a line: later */
                done += nl + 1 - line;
                *nl = '\0';
                command(line);
            }
            fclose(c);
        }
    }
}
