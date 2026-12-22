/*
 * myapp - a game for LeptOS, made from the devkit's c-game template:
 * catch the falling stars with the paddle. Keys (Left/Right or A/D) or a
 * game pad (the D-pad or the left stick) move it; three missed and the
 * game is over; Space, Enter or the pad's A starts again; Esc quits.
 *
 * SDL 2 gives the window, the drawing (its software renderer), the keys
 * and the pads (devkit docs/sdl2.md). libgame (<lgame.h>, devkit
 * docs/porting-games.md) gives the achievements, declared in achievements.json,
 * the stats and a save folder; LeptOS records the time played by itself
 * (the manifest's "game": true). Run outside its pack (lgame_init fails)
 * the game plays the same, without them.
 */
#include <stdio.h>
#include <stdlib.h>
#include "SDL.h"
#include <lgame.h>

#define W 320
#define H 240
#define PADDLE_W 48
#define STARS 4

struct star { float x, y, speed; int live; };

static struct star stars[STARS];
static float paddle = W / 2.0f;
static int score, missed, streak, over;
static int achievements;                /* lgame_init worked */

static void drop(struct star *s)
{
    s->x = 8 + rand() % (W - 16);
    s->y = -(float)(rand() % 120);
    s->speed = 60 + rand() % 40 + score * 2;
    s->live = 1;
}

static void restart(void)
{
    score = missed = streak = over = 0;
    for (int i = 0; i < STARS; i++)
        drop(&stars[i]);
}

/* The game ended: the best score is a stat (lgame_stat_max keeps the
   larger), the last one a file in the save folder. */
static void game_over(SDL_Window *win)
{
    over = 1;
    if (!achievements)
        return;
    int best = lgame_stat_max("best", score);
    lgame_stat_add("games", 1);
    FILE *f = fopen(lgame_save_path("last.txt"), "w");
    if (f) {
        fprintf(f, "%d\n", score);
        fclose(f);
    }
    char title[80];
    snprintf(title, sizeof title, best ? "My App - %d, a new best!" : "My App - %d", score);
    SDL_SetWindowTitle(win, title);
}

static void caught(void)
{
    score++;
    streak++;
    if (!achievements)
        return;
    lgame_unlock("first_catch");
    lgame_progress("hundred", (int)lgame_stat_add("catches", 1));
    if (streak == 10)
        lgame_unlock("steady");
}

static void update(float dt, float move, SDL_Window *win)
{
    if (over)
        return;
    paddle += move * 200 * dt;
    if (paddle < PADDLE_W / 2) paddle = PADDLE_W / 2;
    if (paddle > W - PADDLE_W / 2) paddle = W - PADDLE_W / 2;
    for (int i = 0; i < STARS; i++) {
        struct star *s = &stars[i];
        s->y += s->speed * dt;
        if (s->y >= H - 20 && s->y < H - 12 && s->x > paddle - PADDLE_W / 2 - 4
            && s->x < paddle + PADDLE_W / 2 + 4) {
            caught();
            drop(s);
        } else if (s->y > H) {
            streak = 0;
            if (++missed == 3) {
                game_over(win);
                return;
            }
            drop(s);
        }
    }
}

static void draw(SDL_Renderer *r)
{
    SDL_SetRenderDrawColor(r, 20, 24, 40, 255);
    SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 255, 208, 64, 255);
    for (int i = 0; i < STARS; i++) {
        SDL_Rect s = { (int)stars[i].x - 4, (int)stars[i].y - 4, 8, 8 };
        SDL_RenderFillRect(r, &s);
    }
    SDL_SetRenderDrawColor(r, over ? 120 : 90, over ? 120 : 160, over ? 130 : 230, 255);
    SDL_Rect p = { (int)paddle - PADDLE_W / 2, H - 16, PADDLE_W, 6 };
    SDL_RenderFillRect(r, &p);
    /* The score as pips along the top (a dot each, a bar each ten), the
       misses as red ones on the right. */
    SDL_SetRenderDrawColor(r, 230, 230, 240, 255);
    for (int i = 0; i < score / 10; i++) {
        SDL_Rect b = { 6 + i * 8, 6, 5, 12 };
        SDL_RenderFillRect(r, &b);
    }
    for (int i = 0; i < score % 10; i++) {
        SDL_Rect d = { 6 + (score / 10) * 8 + i * 6, 12, 4, 4 };
        SDL_RenderFillRect(r, &d);
    }
    SDL_SetRenderDrawColor(r, 220, 60, 50, 255);
    for (int i = 0; i < missed; i++) {
        SDL_Rect m = { W - 14 - i * 10, 8, 8, 8 };
        SDL_RenderFillRect(r, &m);
    }
    SDL_RenderPresent(r);
}

int main(void)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) {
        fprintf(stderr, "myapp: %s\n", SDL_GetError());
        return 1;
    }
    /* Which game: the pack's name, from LEPT_APP (LeptOS sets it). */
    achievements = lgame_init(NULL) == 0;

    SDL_Window *win = SDL_CreateWindow("My App", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                       W * 2, H * 2, 0);
    SDL_Renderer *r = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
    if (!r) {
        fprintf(stderr, "myapp: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_RenderSetLogicalSize(r, W, H);          /* drawn at 320x240, shown twice the size */

    SDL_GameController *pad = NULL;
    restart();
    Uint32 last = SDL_GetTicks();
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT)
                goto done;
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE)
                    goto done;
                if (over && (k == SDLK_SPACE || k == SDLK_RETURN)) {
                    restart();
                    SDL_SetWindowTitle(win, "My App");
                }
            }
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad)
                pad = SDL_GameControllerOpen(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad
                && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                SDL_GameControllerClose(pad);
                pad = NULL;
            }
            if (e.type == SDL_CONTROLLERBUTTONDOWN && over
                && e.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                restart();
                SDL_SetWindowTitle(win, "My App");
            }
        }

        const Uint8 *keys = SDL_GetKeyboardState(NULL);
        float move = (float)((keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D])
                             - (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]));
        if (pad) {
            float x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
            if (x > 0.2f || x < -0.2f) move = x;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) move = -1;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) move = 1;
        }

        Uint32 now = SDL_GetTicks();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        update(dt, move, win);
        draw(r);
        SDL_Delay(15);
    }
done:
    if (pad)
        SDL_GameControllerClose(pad);
    SDL_Quit();
    return 0;
}
