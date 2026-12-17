/*
 * myapp - an OpenGL app for LeptOS, made from the devkit's c-opengl
 * template: a triangle turning in an SDL 2 window. GL is LeptOS's own
 * OpenGL 1.1, in software (libGL.so); SDL gives the window, the context
 * and the events (devkit docs/sdl2.md).
 *
 * The shape of every SDL GL program: ask for a depth buffer, open an
 * SDL_WINDOW_OPENGL window, make a context, then draw a frame and
 * SDL_GL_SwapWindow it, again and again, handling events in between.
 * Esc or closing the window quits; the window can be resized.
 */
#include <stdio.h>
#include "SDL.h"
#include <GL/gl.h>

static void reshape(int w, int h)
{
    glViewport(0, 0, w, h > 0 ? h : 1);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float aspect = (float)w / (h > 0 ? h : 1);
    glOrtho(-aspect, aspect, -1, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
}

int main(void)
{
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "myapp: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
    SDL_Window *win = SDL_CreateWindow("My App", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                       400, 300, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
    if (!ctx) {
        fprintf(stderr, "myapp: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);          /* at most 60 frames a second */

    int w, h;
    SDL_GL_GetDrawableSize(win, &w, &h);
    reshape(w, h);
    glClearColor(0.1f, 0.1f, 0.15f, 1);

    for (;;) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT ||
                (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE))
                goto done;
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_RESIZED) {
                SDL_GL_GetDrawableSize(win, &w, &h);
                reshape(w, h);
            }
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glLoadIdentity();
        glRotatef(SDL_GetTicks() * 0.05f, 0, 0, 1);
        glBegin(GL_TRIANGLES);
        glColor3f(1, 0.3f, 0.2f);
        glVertex2f(0, 0.8f);
        glColor3f(0.2f, 0.9f, 0.3f);
        glVertex2f(-0.7f, -0.5f);
        glColor3f(0.2f, 0.4f, 1);
        glVertex2f(0.7f, -0.5f);
        glEnd();
        SDL_GL_SwapWindow(win);
    }
done:
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
