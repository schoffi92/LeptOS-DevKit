/*
 * rules.h - the rules of chess in C, as src/chess.lua has them in Lua: the
 * same squares (0x88), pieces, moves and FEN. For chesscore.c and
 * tools/mktables.c.
 */
#ifndef RULES_H
#define RULES_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { F_EP = 1, F_CASTLE = 2, F_DOUBLE = 4 };
#define FROM(m) ((m) & 127)
#define TO(m) (((m) >> 7) & 127)
#define PROMO(m) (((m) >> 14) & 7)
#define FLAG(m) ((m) >> 17)
#define MAXMOVES 256

struct undo { int move, cap, castle, ep, half; uint64_t hash; };
struct pos {
    uint8_t b[128];
    int side, castle, ep, half, king[2];    /* side: 0 or 8; king[side >> 3] */
    uint64_t hash;
};

static const int8_t dirs_knight[] = { 14, 18, 31, 33, -14, -18, -31, -33, 0 };
static const int8_t dirs_king[] = { 1, -1, 16, -16, 15, -15, 17, -17, 0 };   /* lines, then diagonals */
static const int8_t dirs_line[] = { 1, -1, 16, -16, 0 };
static const int8_t dirs_diag[] = { 15, -15, 17, -17, 0 };

static uint64_t z_piece[15][128], z_side, z_castle[16], z_ep[8];

static void rules_init(void)
{
    static int done;
    if (done) return;
    uint64_t x = 0x2545F4914F6CDD1Dull;
#define RND() (x ^= x << 13, x ^= x >> 7, x ^= x << 17, x)
    for (int p = 1; p <= 14; p++) for (int s = 0; s < 128; s++) z_piece[p][s] = RND();
    z_side = RND();
    for (int i = 0; i < 16; i++) z_castle[i] = RND();
    for (int i = 0; i < 8; i++) z_ep[i] = RND();
#undef RND
    done = 1;
}

static int attacked(const struct pos *p, int s, int by)
{
    const uint8_t *b = p->b;
    int d = by ? 16 : -16, a;
    a = s + d - 1; if (!(a & 0x88) && b[a] == PAWN + by) return 1;
    a = s + d + 1; if (!(a & 0x88) && b[a] == PAWN + by) return 1;
    for (int i = 0; i < 8; i++) {
        a = s + dirs_knight[i];
        if (!(a & 0x88) && b[a] == KNIGHT + by) return 1;
    }
    for (int i = 0; i < 8; i++) {
        int step = dirs_king[i];
        a = s + step;
        if (!(a & 0x88) && b[a] == KING + by) return 1;
        for (; !(a & 0x88); a += step)
            if (b[a]) {
                if (b[a] == QUEEN + by || b[a] == (i < 4 ? ROOK : BISHOP) + by) return 1;
                break;
            }
    }
    return 0;
}
static int in_check(const struct pos *p) { return attacked(p, p->king[p->side >> 3], p->side ^ 8); }

/* NULL, or what is wrong */
static inline const char *set_fen(struct pos *p, const char *f)
{
    static const char letters[] = " PNBRQK  pnbrqk", rights[] = "KQkq";
    int kings[2] = { 0, 0 };
    rules_init();
    memset(p, 0, sizeof *p);
    p->ep = -1;
    int r = 7, c = 0;
    for (; *f && *f != ' '; f++) {
        if (*f == '/') { if (c != 8 || r == 0) return "bad rank"; r--; c = 0; }
        else if (*f >= '1' && *f <= '8') c += *f - '0';
        else {
            const char *l = strchr(letters + 1, *f);
            if (!l || *l == ' ' || c > 7) return "bad piece";
            int k = (int)(l - letters), s = r * 16 + c++;
            p->b[s] = (uint8_t)k;
            p->hash ^= z_piece[k][s];
            if ((k & 7) == KING) { p->king[k >> 3] = s; kings[k >> 3]++; }
        }
    }
    if (r != 0 || c != 8 || kings[0] != 1 || kings[1] != 1) return "bad board";
    if (*f++ != ' ' || (*f != 'w' && *f != 'b')) return "whose move?";
    p->side = *f++ == 'w' ? 0 : 8;
    while (*f == ' ') f++;
    for (; *f && *f != ' '; f++) {
        const char *l = strchr(rights, *f);
        if (l) p->castle |= 1 << (l - rights);
    }
    if (p->b[4] != KING) p->castle &= 12;
    if (p->b[0x74] != KING + 8) p->castle &= 3;
    if (p->b[7] != ROOK) p->castle &= 14;
    if (p->b[0] != ROOK) p->castle &= 13;
    if (p->b[0x77] != ROOK + 8) p->castle &= 11;
    if (p->b[0x70] != ROOK + 8) p->castle &= 7;
    while (*f == ' ') f++;
    if (*f >= 'a' && *f <= 'h' && (f[1] == '3' || f[1] == '6')) p->ep = (f[1] - '1') * 16 + *f - 'a';
    while (*f && *f != ' ') f++;
    p->half = atoi(f);
    p->hash ^= z_castle[p->castle];
    if (p->side) p->hash ^= z_side;
    if (p->ep >= 0) p->hash ^= z_ep[p->ep & 7];
    if (attacked(p, p->king[(p->side ^ 8) >> 3], p->side)) return "the side not to move is in check";
    return NULL;
}

/* Moves that may leave the own king in check */
static int pseudo(const struct pos *p, int *out, int caps)
{
    static const int8_t *const dirs[] = { 0, 0, dirs_knight, dirs_diag, dirs_line, dirs_king, dirs_king };
    const uint8_t *b = p->b;
    int n = 0, me = p->side, up = me ? -16 : 16, home = me ? 6 : 1, last = me ? 0 : 7;
    for (int s = 0; s < 128; s = (s + 9) & ~8) {
        if (!b[s] || (b[s] & 8) != me) continue;
        int k = b[s] & 7;
        if (k == PAWN) {
            for (int d = -1; d <= 1; d++) {
                int t = s + up + d, flag = 0;
                if (t & 0x88) continue;
                if (d == 0) {
                    if (b[t]) continue;
                    if (caps && t >> 4 != last) continue;
                    if (!caps && s >> 4 == home && !b[t + up]) out[n++] = s | (t + up) << 7 | F_DOUBLE << 17;
                } else if (b[t]) { if ((b[t] & 8) == me) continue; }
                else if (t == p->ep && b[t - up] == PAWN + (me ^ 8)) flag = F_EP;
                else continue;
                if (t >> 4 == last) for (int q = QUEEN; q >= KNIGHT; q--) out[n++] = s | t << 7 | q << 14;
                else out[n++] = s | t << 7 | flag << 17;
            }
        } else for (const int8_t *d = dirs[k]; *d; d++)
            for (int t = s + *d; !(t & 0x88); t += *d) {
                if (b[t]) { if ((b[t] & 8) != me) out[n++] = s | t << 7; break; }
                if (!caps) out[n++] = s | t << 7;
                if (k == KNIGHT || k == KING) break;
            }
    }
    int rights = me ? p->castle >> 2 : p->castle & 3, s = me ? 0x74 : 4, op = me ^ 8;
    if (!caps && rights && !attacked(p, s, op)) {
        if ((rights & 1) && !b[s + 1] && !b[s + 2] && !attacked(p, s + 1, op))
            out[n++] = s | (s + 2) << 7 | F_CASTLE << 17;
        if ((rights & 2) && !b[s - 1] && !b[s - 2] && !b[s - 3] && !attacked(p, s - 1, op))
            out[n++] = s | (s - 2) << 7 | F_CASTLE << 17;
    }
    return n;
}

static int keep(int s)
{
    switch (s) {
    case 0x00: return 13; case 0x07: return 14; case 0x04: return 12;
    case 0x70: return 7; case 0x77: return 11; case 0x74: return 3;
    }
    return 15;
}

static void unmake(struct pos *p, const struct undo *u);

/* 0, and nothing played, if it leaves the own king in check */
static int make(struct pos *p, int m, struct undo *u)
{
    uint8_t *b = p->b;
    int me = p->side, from = FROM(m), to = TO(m), flag = FLAG(m), x = b[from], capsq = to;
    if (flag == F_EP) capsq = to + (me ? 16 : -16);
    int cap = b[capsq], y = PROMO(m) ? PROMO(m) + me : x;
    *u = (struct undo){ m, cap, p->castle, p->ep, p->half, p->hash };
    if (cap) { b[capsq] = 0; p->hash ^= z_piece[cap][capsq]; }
    b[from] = 0;
    b[to] = (uint8_t)y;
    p->hash ^= z_piece[x][from] ^ z_piece[y][to];
    if ((x & 7) == KING) p->king[me >> 3] = to;
    if (flag == F_CASTLE) {
        int rf = to > from ? to + 1 : to - 2, rt = to > from ? to - 1 : to + 1;
        b[rt] = b[rf]; b[rf] = 0;
        p->hash ^= z_piece[ROOK + me][rf] ^ z_piece[ROOK + me][rt];
    }
    if (p->ep >= 0) p->hash ^= z_ep[p->ep & 7];
    p->ep = -1;
    if (flag == F_DOUBLE) {
        int op = PAWN + (me ^ 8);
        if ((!((to + 1) & 0x88) && b[to + 1] == op) || (!((to - 1) & 0x88) && b[to - 1] == op)) {
            p->ep = (from + to) / 2;
            p->hash ^= z_ep[p->ep & 7];
        }
    }
    int c = p->castle & keep(from) & keep(to);
    p->hash ^= z_castle[p->castle] ^ z_castle[c] ^ z_side;
    p->castle = c;
    p->half = (x & 7) == PAWN || cap ? 0 : p->half + 1;
    p->side = me ^ 8;
    if (attacked(p, p->king[me >> 3], me ^ 8)) { unmake(p, u); return 0; }
    return 1;
}

static void unmake(struct pos *p, const struct undo *u)
{
    uint8_t *b = p->b;
    int m = u->move, from = FROM(m), to = TO(m), flag = FLAG(m);
    p->side ^= 8;
    int me = p->side, x = PROMO(m) ? PAWN + me : b[to];
    b[from] = (uint8_t)x;
    b[to] = 0;
    if (flag == F_EP) b[to + (me ? 16 : -16)] = (uint8_t)u->cap; else b[to] = (uint8_t)u->cap;
    if ((x & 7) == KING) p->king[me >> 3] = from;
    if (flag == F_CASTLE) {
        int rf = to > from ? to + 1 : to - 2, rt = to > from ? to - 1 : to + 1;
        b[rf] = b[rt]; b[rt] = 0;
    }
    p->castle = u->castle; p->ep = u->ep; p->half = u->half; p->hash = u->hash;
}
#endif
