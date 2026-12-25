/*
 * demo.c - the four levels in turn, 30 seconds each, then again: a fade
 * from and to black around each, its title card, and the HUD.
 */
#include "demo.h"

#include <math.h>
#include <stdio.h>

static const struct level *const levels[] = { &level_noir, &level_retro, &level_wonder,
                                                &level_lane };
#define NLEVELS ((int)(sizeof levels / sizeof levels[0]))
static int ready[NLEVELS];

int demo_levels(void) { return NLEVELS; }
const char *demo_level_name(int i) { return levels[i]->name; }

static void title_card(const struct level *lv, int i, double lt, int w, int h)
{
    float a = smooth01((float)(lt - 0.6) / 0.6f) * (1 - smooth01((float)(lt - 3.6) / 0.6f));
    if (a <= 0)
        return;
    float big = floorf(h / 60.0f) > 2 ? floorf(h / 60.0f) : 2;
    float small = big > 3 ? floorf(big / 2) : 1.5f;
    char num[16];
    snprintf(num, sizeof num, "%d / %d", i + 1, NLEVELS);
    float bw = text_width(lv->name, big), y = h * 0.62f;
    rect(0, y - big * 2 - small * 10, w, big * 13 + small * 17, 0, 0, 0, 0.55f * a);
    glColor4f(0, 0, 0, a);
    text_blocks((w - bw) / 2 + big * 0.5f, y + big * 0.5f, big, lv->name);
    glColor4f(1, 1, 1, a);
    text_blocks((w - bw) / 2, y, big, lv->name);
    glColor4f(0.8f, 0.8f, 0.8f, a);
    text_blocks((w - text_width(lv->tagline, small)) / 2, y + big * 10, small, lv->tagline);
    glColor4f(1, 1, 1, a * 0.7f);
    text_blocks((w - text_width(num, small)) / 2, y - big - small * 7, small, num);
}

void demo_draw(double t, int w, int h, const char *hud)
{
    double total = NLEVELS * LEVEL_SECONDS;
    t = fmod(t, total);
    if (t < 0)
        t += total;
    int i = (int)(t / LEVEL_SECONDS);
    if (i >= NLEVELS)
        i = NLEVELS - 1;
    double lt = t - i * LEVEL_SECONDS;
    const struct level *lv = levels[i];
    if (!ready[i]) {
        reset_state();
        lv->init();
        ready[i] = 1;
    }

    reset_state();
    glViewport(0, 0, w, h);
    lv->draw(lt, w, h);

    ortho_begin(w, h);
    title_card(lv, i, lt, w, h);
    float fade = 0;
    if (lt < 0.8)
        fade = 1 - (float)lt / 0.8f;
    else if (lt > LEVEL_SECONDS - 0.8)
        fade = (float)(lt - (LEVEL_SECONDS - 0.8)) / 0.8f;
    if (fade > 0)
        rect(0, 0, w, h, 0, 0, 0, fade);
    if (hud) {
        glColor4f(0, 0, 0, 0.8f);
        text_bitmap(9, 9, hud);
        glColor4f(1, 1, 0.6f, 1);
        text_bitmap(8, 8, hud);
    }
    ortho_end();
}

void demo_shutdown(void)
{
    for (int i = 0; i < NLEVELS; i++)
        if (ready[i]) {
            levels[i]->done();
            ready[i] = 0;
        }
}
