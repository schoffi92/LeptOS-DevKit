/*
 * myapp - a window app for LeptOS, made from the devkit's c-window
 * template: a button to click, a count, and the keyboard. It shows the
 * shape of every gfx program: open a window, draw, gfx_show, then wait for
 * events and draw again (devkit docs/gfx_api.md).
 *
 * Its text is marked for translation: _("...") and ngettext. make pot
 * collects it into locale/myapp.pot; a translation, locale/<lang>.po, goes
 * into the pack, and the user's language picks it (devkit docs/c-apps.md).
 */
#include <stdio.h>
#include <libintl.h>
#include <gfx.h>

#define _(s) gettext(s)

#define W 320
#define H 200

static int count;

/* The button's rectangle. */
static const int bx = 100, by = 110, bw = 120, bh = 40;

static void draw(struct gfx_window *w)
{
    int s = gfx_font_scale(w);          /* the scale UI text wants */
    char text[64];

    gfx_fill(w, 0, 0, w->width, w->height, 0x1E2430);
    gfx_text(w, 20, 20, _("My App"), 0xFFD060, s + 1);
    snprintf(text, sizeof text, ngettext("Clicked %d time", "Clicked %d times", count), count);
    gfx_text(w, 20, 64, text, 0xFFFFFF, s);

    gfx_fill(w, bx, by, bw, bh, 0x3A6EA5);
    const char *label = _("Click me");
    gfx_text(w, bx + (bw - gfx_text_width(w, label, s)) / 2, by + 12, label, 0xFFFFFF, s);
    gfx_text(w, 20, H - 24, _("Space: +1   R: reset   Esc: quit"), 0x8090A0, 1);
    gfx_show(w);
}

int main(void)
{
    /* The translations in the pack (/apps/<name>/locale), in the user's
       language. */
    bindtextdomain("myapp", "/apps/myapp/locale");
    textdomain("myapp");

    struct gfx_window w;
    if (gfx_open(&w, W, H, _("My App")) < 0) {
        fprintf(stderr, "myapp: no display\n");
        return 1;
    }
    gfx_request_focus(&w);
    draw(&w);
    for (;;) {
        struct gfx_event ev;
        gfx_wait(&w, &ev);
        if (ev.type == WIN_EVENT_CLOSE)
            break;
        if (ev.type == WIN_EVENT_MOUSE && ev.kind == WIN_MOUSE_PRESS && (ev.buttons & INPUT_BUTTON_LEFT) &&
            ev.x >= bx && ev.x < bx + bw && ev.y >= by && ev.y < by + bh) {
            count++;
            draw(&w);
        }
        if (ev.type == WIN_EVENT_KEY && ev.key.pressed) {
            if (ev.key.scancode == 0x01)            /* Esc */
                break;
            if (ev.key.ch == ' ')
                count++;
            else if (ev.key.ch == 'r' || ev.key.ch == 'R')
                count = 0;
            draw(&w);
        }
    }
    gfx_close(&w);
    return 0;
}
