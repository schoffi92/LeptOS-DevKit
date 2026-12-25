/*
 * main.c - Alley Demo's window: SDL 2 with LeptOS's OpenGL 1.1.
 *
 *   alleydemo                 the demo, looping, in a 640x360 window
 *   alleydemo -level N        start at level N (1-4)
 *   alleydemo -size WxH       another window size
 *   alleydemo -fullscreen
 *   alleydemo -bench          the four levels once, as fast as they draw;
 *                             prints each level's frames a second, then quits
 *   alleydemo -shots DIR      saves DIR/alley-<level>-<second>.png at 5, 15
 *                             and 25 seconds into each level, then quits
 *
 * Keys: Right or Space next level, Left the one before, P pause,
 * F shows frames a second, Esc quits.
 */
#include "demo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SDL.h"

/* The demo starts on a 16 KiB stack otherwise (devkit docs/c-apps.md). */
const unsigned long posix_stack_size = 1024 * 1024;

static void shots(SDL_Window *win, const char *dir, int w, int h)
{
    static const int secs[] = { 5, 15, 25 };
    for (int lv = 0; lv < demo_levels(); lv++)
        for (int s = 0; s < 3; s++) {
            double t = lv * LEVEL_SECONDS + secs[s];
            /* A few frames before: the retro level blends the last ones in. */
            for (double u = t - 0.2; u < t; u += 1.0 / 30)
                demo_draw(u, w, h, NULL);
            demo_draw(t, w, h, NULL);
            char path[512];
            snprintf(path, sizeof path, "%s/alley-%d-%02d.png", dir, lv + 1, secs[s]);
            if (png_save(path, w, h) != 0)
                fprintf(stderr, "alleydemo: cannot write %s\n", path);
            else
                printf("%s\n", path);
            SDL_GL_SwapWindow(win);
        }
}

int main(int argc, char **argv)
{
    int w = 640, h = 360, start = 1, bench = 0, fullscreen = 0;
    const char *shotdir = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-level") && i + 1 < argc)
            start = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-size") && i + 1 < argc)
            sscanf(argv[++i], "%dx%d", &w, &h);
        else if (!strcmp(argv[i], "-bench"))
            bench = 1;
        else if (!strcmp(argv[i], "-fullscreen"))
            fullscreen = 1;
        else if (!strcmp(argv[i], "-shots") && i + 1 < argc)
            shotdir = argv[++i];
        else {
            fprintf(stderr, "usage: alleydemo [-level 1-4] [-size WxH] [-fullscreen] "
                            "[-bench] [-shots DIR]\n");
            return 2;
        }
    }
    if (start < 1 || start > demo_levels())
        start = 1;

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "alleydemo: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);    /* the noir puddles */
    SDL_Window *win = SDL_CreateWindow("Alley Demo", SDL_WINDOWPOS_UNDEFINED,
                                       SDL_WINDOWPOS_UNDEFINED, w, h,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
                                       | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    if (!ctx) {
        fprintf(stderr, "alleydemo: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(bench ? 0 : 1);
    SDL_GL_GetDrawableSize(win, &w, &h);

    if (shotdir) {
        shots(win, shotdir, w, h);
        goto done;
    }

    double t = (start - 1) * LEVEL_SECONDS;
    double total = demo_levels() * LEVEL_SECONDS;
    int paused = 0, show_fps = bench, frames = 0, level_frames = 0, level = start - 1;
    Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    Uint64 fps_since = last, level_since = last;
    char hud[64] = "";

    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                goto done;
            if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode k = ev.key.keysym.sym;
                int cur = (int)(t / LEVEL_SECONDS);
                if (k == SDLK_ESCAPE)
                    goto done;
                else if (k == SDLK_RIGHT || k == SDLK_SPACE)
                    t = ((cur + 1) % demo_levels()) * LEVEL_SECONDS;
                else if (k == SDLK_LEFT)
                    t = ((cur + demo_levels() - 1) % demo_levels()) * LEVEL_SECONDS;
                else if (k == SDLK_p)
                    paused = !paused;
                else if (k == SDLK_f)
                    show_fps = !show_fps;
            }
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_RESIZED)
                SDL_GL_GetDrawableSize(win, &w, &h);
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (double)(now - last) / freq;
        last = now;
        if (dt > 0.1)
            dt = 0.1;           /* a stall does not skip the scene */
        if (!paused)
            t += dt;

        int cur = (int)(t / LEVEL_SECONDS);
        if (cur != level) {     /* a level ended */
            if (bench) {
                double secs = (double)(now - level_since) / freq;
                printf("%-12s %5d frames  %6.1f frames a second\n", demo_level_name(level),
                       level_frames, level_frames / secs);
                fflush(stdout);
                if (t >= total)
                    break;
            }
            level = cur % demo_levels();
            level_frames = 0;
            level_since = now;
        }
        if (t >= total)
            t -= total;

        if ((double)(now - fps_since) / freq >= 0.5) {
            snprintf(hud, sizeof hud, "%.1f FPS  %dx%d", frames / ((double)(now - fps_since) / freq),
                     w, h);
            frames = 0;
            fps_since = now;
        }
        demo_draw(t, w, h, show_fps ? hud : NULL);
        SDL_GL_SwapWindow(win);
        frames++;
        level_frames++;
    }
done:
    demo_shutdown();
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
