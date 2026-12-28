/*
 * mktables.c - make assets/endings.bin: for every position of king and
 * queen, king and rook, and king and pawn against a king, how many moves it
 * is to mate. Run by `make` on the PC (gcc -fopenmp); src/endgame.lua reads the file.
 *
 * Three tables, one byte a position, White is the side with the piece:
 *   queen, rook   [Black to move][white king: 10][black king: 64][piece: 64]
 *                 the white king turned or mirrored into the triangle a1-d1-d4
 *   pawn          [Black to move][pawn: files a-d, ranks 2-7][wk: 64][bk: 64]
 * A byte: 0 a draw, 255 not a legal position, else half moves to mate + 1.
 */
#include <stdio.h>
#include "../csrc/rules.h"

enum { DRAW = 0, NONE = 255 };
static uint8_t full[3][2][64][64][64];          /* [piece][side][wk][bk][piece square] */
static const int kinds[3] = { QUEEN, ROOK, PAWN };

static int x88(int s) { return (s & 7) + (s >> 3) * 16; }
static int s64(int s) { return (s & 7) + (s >> 4) * 8; }

static int set(struct pos *p, int t, int side, int wk, int bk, int s)
{
    if (wk == bk || wk == s || bk == s) return 0;
    if (kinds[t] == PAWN && (s < 8 || s >= 56)) return 0;
    memset(p->b, 0, sizeof p->b);
    p->b[p->king[0] = x88(wk)] = KING;
    p->b[p->king[1] = x88(bk)] = KING + 8;
    p->b[x88(s)] = (uint8_t)kinds[t];
    p->side = side ? 8 : 0;
    p->castle = 0; p->ep = -1; p->half = 0; p->hash = 0;
    return !attacked(p, p->king[side ? 0 : 1], p->side);
}

/* The value after a move, from what is known so far. */
static int look(const struct pos *p, int m)
{
    int s = -1, k = 0;
    for (int i = 0; i < 128; i = (i + 9) & ~8)
        if (p->b[i] && (p->b[i] & 7) != KING) { s = i; k = p->b[i] & 7; }
    if (s < 0 || PROMO(m) == KNIGHT || PROMO(m) == BISHOP) return DRAW;
    int t = k == QUEEN ? 0 : k == ROOK ? 1 : 2;
    return full[t][p->side >> 3][s64(p->king[0])][s64(p->king[1])][s64(s)];
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: mktables endings.bin\n"); return 2; }
    rules_init();
    for (int t = 0; t < 3; t++) {
        for (int pass = 0, changed = 1; changed; pass++) {
            changed = 0;
            for (int side = 1; side >= 0; side--)
            /* Black is mated after an even number of half moves, White mates
               after an odd one: only one side's values can be new now */
            if (pass == 0 || side == !(pass & 1))
            /* ... and it reads only the other side's: any order will do */
            #pragma omp parallel for schedule(dynamic, 4) num_threads(4) reduction(|:changed)
            for (int wk = 0; wk < 64; wk++) for (int bk = 0; bk < 64; bk++) for (int s = 0; s < 64; s++) {
                uint8_t *v = &full[t][side][wk][bk][s];
                struct pos p = { .ep = -1 };
                if (pass && *v) continue;
                if (!set(&p, t, side, wk, bk, s)) { *v = NONE; continue; }
                int mv[MAXMOVES], n = pseudo(&p, mv, 0), legal = 0, best = 0, worst = 0, draws = 0;
                for (int i = 0; i < n; i++) {
                    struct undo u;
                    if (!make(&p, mv[i], &u)) continue;
                    legal++;
                    int w = look(&p, mv[i]);
                    unmake(&p, &u);
                    if (w == DRAW) draws++;
                    else { if (!best || w < best) best = w; if (w > worst) worst = w; }
                }
                int now = 0;
                if (!legal) now = side && in_check(&p) ? 1 : 0;
                else if (side) now = draws ? 0 : worst + 1;
                else now = best ? best + 1 : 0;
                /* in order of length, so that a value is final when it is written */
                if (now && now == pass + 1) { *v = (uint8_t)now; changed = 1; }
            }
            /* The first promotions that win come only at the length of the
               queen's mate after them. */
            if (kinds[t] == PAWN && pass < 24) changed = 1;
        }
    }
    FILE *f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    for (int t = 0; t < 2; t++)
        for (int side = 0; side < 2; side++)
            for (int r = 0; r < 4; r++) for (int c = r; c < 4; c++)
                fwrite(full[t][side][r * 8 + c], 1, 64 * 64, f);
    for (int side = 0; side < 2; side++)
        for (int c = 0; c < 4; c++) for (int r = 1; r < 7; r++)
            for (int wk = 0; wk < 64; wk++) for (int bk = 0; bk < 64; bk++)
                fputc(full[2][side][wk][bk][r * 8 + c], f);
    if (fclose(f)) { perror(argv[1]); return 1; }
    return 0;
}
