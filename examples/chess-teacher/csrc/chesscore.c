/*
 * chesscore.c - require "chesscore": the computer opponent and fast move
 * counting, in C. Without it (the simulator loads no C modules) the app
 * uses src/engine_lua.lua, which has the same evaluation and interface.
 *
 *   s = chesscore.search(fen, { ms =, depth =, nodes =, noise =, seed =,
 *                               past = { hashes of positions already seen } })
 *   r = s:poll()     nil while it thinks, then { move = <integer, as in
 *                    chess.lua>, score = <centipawns, for the side to move>,
 *                    depth =, nodes =, pv = { moves } }
 *   r = s:wait()     the same, but waits
 *   s:stop()         makes it end soon with what it has
 *   chesscore.perft(fen, depth), chesscore.moves(fen), chesscore.eval(fen)
 *
 * The search runs in a thread, so that the window stays alive, with a stack
 * of its own: LeptOS programs may have as little as 16 KiB.
 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include "lua.h"
#include "lauxlib.h"
#include "rules.h"

#define MATE 30000
#define MAXPLY 64
#define TT_SIZE (1 << 16)
#define STACK (512 * 1024)
#define TYPE "chesscore.search"

struct tt { uint64_t key; int32_t move; int16_t score; int8_t depth; uint8_t kind; };
enum { EXACT = 1, LOWER, UPPER };

struct search {
    struct pos p;
    int max_depth, noise;
    long ms, max_nodes, nodes;
    uint64_t seed, path[MAXPLY + 128];
    int past;                               /* path[0..past-1]: before the root */
    atomic_int stop, done;
    int joined;
    int64_t start;
    int best, score, depth, npv, pv[MAXPLY];
    int killer[MAXPLY][2], hist[16][128];
    int moves[MAXPLY][MAXMOVES], order[MAXPLY][MAXMOVES];
    struct tt *tt;
    pthread_t thread;
};

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- Evaluation: src/engine_lua.lua has the same ----------------------- */
static const int value[] = { 0, 100, 320, 330, 500, 900, 0 };
static const int centre[] = { 0, 1, 2, 3, 3, 2, 1, 0 };

static int evaluate(const struct pos *p)
{
    int score[2] = { 0, 0 }, pieces[2] = { 0, 0 }, bishops[2] = { 0, 0 };
    int pawns[2][10] = { { 0 } };
    for (int s = 0; s < 128; s = (s + 9) & ~8) {
        int x = p->b[s], c = x >> 3;
        if (!x) continue;
        if ((x & 7) == PAWN) pawns[c][(s & 7) + 1]++;
        else if ((x & 7) != KING) pieces[c] += value[x & 7];
        if ((x & 7) == BISHOP) bishops[c]++;
    }
    int end = pieces[0] + pieces[1] <= 2600;
    for (int s = 0; s < 128; s = (s + 9) & ~8) {
        int x = p->b[s], c = x >> 3;
        if (!x) continue;
        int f = s & 7, r = c ? 7 - (s >> 4) : s >> 4, mid = centre[f] + centre[r], v = value[x & 7];
        switch (x & 7) {
        case PAWN: {
            v += r * (end ? 8 : 3) + (centre[f] == 3 ? r * 6 : 0);
            if (pawns[c][f + 1] > 1) v -= 12;
            if (!pawns[c][f] && !pawns[c][f + 2]) v -= 12;
            int passed = 1, up = c ? -16 : 16;
            for (int t = s + up; !(t & 0x88) && passed; t += up)
                for (int d = -1; d <= 1; d++)
                    if (!((t + d) & 0x88) && p->b[t + d] == PAWN + (c ? 0 : 8)) passed = 0;
            if (passed) v += r * r * (end ? 5 : 2);
            break;
        }
        case KNIGHT: v += mid * 8 - 20 - (r == 0 ? 10 : 0); break;
        case BISHOP: v += mid * 4 - (r == 0 ? 12 : 0); break;
        case ROOK:
            if (r == 6) v += 15;
            if (!pawns[c][f + 1]) v += pawns[!c][f + 1] ? 10 : 20;
            break;
        case QUEEN: v += mid * 2; break;
        case KING:
            if (end) v += mid * 8;
            else {
                v += r == 0 ? (f == 6 || f <= 2 ? 30 : f == 7 ? 20 : 0) : -20 * r;
                for (int d = -1; d <= 1; d++) {
                    int t = s + (c ? -16 : 16) + d;
                    if (!(t & 0x88) && p->b[t] == PAWN + (c << 3)) v += 10;
                }
            }
        }
        score[c] += v;
    }
    for (int c = 0; c < 2; c++) {
        if (bishops[c] > 1) score[c] += 30;
        /* Against a bare king: to the edge with it, and the own king near. */
        int none = 1;
        for (int f = 1; f <= 8; f++) if (pawns[!c][f]) none = 0;
        if (none && !pieces[!c] && pieces[c] >= 500) {
            int k = p->king[!c], o = p->king[c];
            int df = abs((k & 7) - (o & 7)), dr = abs((k >> 4) - (o >> 4));
            score[c] += 20 * (6 - centre[k & 7] - centre[k >> 4]) + 8 * (14 - df - dr);
        }
    }
    int v = score[0] - score[1];
    return (p->side ? -v : v) + 8;
}

/* ---- Search -------------------------------------------------------------- */
static int leaf(struct search *s)
{
    int v = evaluate(&s->p);
    if (s->noise) {
        uint64_t h = (s->p.hash ^ s->seed) * 0x9E3779B97F4A7C15ull;
        v += (int)((h >> 40) % (uint64_t)(2 * s->noise + 1)) - s->noise;
    }
    return v;
}

static int out_of_time(struct search *s)
{
    if ((++s->nodes & 1023) == 0 && s->ms > 0 && now_ms() - s->start >= s->ms) s->stop = 1;
    if (s->max_nodes > 0 && s->nodes >= s->max_nodes) s->stop = 1;
    return s->stop && s->depth > 0;         /* one depth is always finished */
}

static int pick(int *moves, int *order, int n, int i)
{
    int b = i;
    for (int j = i + 1; j < n; j++) if (order[j] > order[b]) b = j;
    int m = moves[b]; moves[b] = moves[i]; moves[i] = m;
    int o = order[b]; order[b] = order[i]; order[i] = o;
    return m;
}

static int capture_order(const struct pos *p, int m)
{
    int cap = FLAG(m) == F_EP ? PAWN : p->b[TO(m)] & 7;
    if (!cap && !PROMO(m)) return 0;
    return 1000000 + value[cap] * 16 + value[PROMO(m)] * 16 - (p->b[FROM(m)] & 7);
}

static int quiet(struct search *s, int alpha, int beta, int ply)
{
    if (out_of_time(s)) return 0;
    int v = leaf(s);
    if (v >= beta || ply >= MAXPLY - 1) return v;
    if (v > alpha) alpha = v;
    int *mv = s->moves[ply], *od = s->order[ply], n = pseudo(&s->p, mv, 1);
    for (int i = 0; i < n; i++) od[i] = capture_order(&s->p, mv[i]);
    for (int i = 0; i < n; i++) {
        int m = pick(mv, od, n, i), cap = FLAG(m) == F_EP ? PAWN : s->p.b[TO(m)] & 7;
        if (v + value[cap] + value[PROMO(m)] + 200 < alpha) continue;
        struct undo u;
        if (!make(&s->p, m, &u)) continue;
        int w = -quiet(s, -beta, -alpha, ply + 1);
        unmake(&s->p, &u);
        if (s->stop && s->depth > 0) return 0;
        if (w > v) v = w;
        if (w > alpha) alpha = w;
        if (alpha >= beta) break;
    }
    return v;
}

static int drawn(struct search *s, int ply)
{
    if (s->p.half >= 100) return 1;
    int at = s->past + ply, first = at - s->p.half;
    for (int i = at - 2; i >= 0 && i >= first; i -= 2)
        if (s->path[i] == s->p.hash) return 1;
    return 0;
}

static int has_pieces(const struct pos *p)
{
    for (int s = 0; s < 128; s = (s + 9) & ~8)
        if (p->b[s] && (p->b[s] & 8) == p->side && (p->b[s] & 7) != PAWN && (p->b[s] & 7) != KING) return 1;
    return 0;
}

static int alphabeta(struct search *s, int depth, int alpha, int beta, int ply, int null_ok)
{
    struct pos *p = &s->p;
    int check = in_check(p);
    if (check) depth++;
    if (ply >= MAXPLY - 1) return leaf(s);
    s->path[s->past + ply] = p->hash;
    if (ply > 0 && drawn(s, ply)) return 0;
    if (depth <= 0) return quiet(s, alpha, beta, ply);
    if (out_of_time(s)) return 0;
    if (ply > 0) {
        if (alpha < -MATE + ply) alpha = -MATE + ply;
        if (beta > MATE - ply - 1) beta = MATE - ply - 1;
        if (alpha >= beta) return alpha;
    }
    struct tt *t = &s->tt[p->hash & (TT_SIZE - 1)];
    int first = ply == 0 ? s->best : 0;
    if (t->key == p->hash) {
        if (!first) first = t->move;
        int v = t->score;
        if (v > MATE - 1000) v -= ply; else if (v < -MATE + 1000) v += ply;
        if (ply > 0 && t->depth >= depth
            && (t->kind == EXACT || (t->kind == LOWER && v >= beta) || (t->kind == UPPER && v <= alpha))) return v;
    }
    if (null_ok && !check && depth >= 3 && ply > 0 && beta < MATE - 1000 && has_pieces(p) && leaf(s) >= beta) {
        int ep = p->ep;
        uint64_t h = p->hash;
        if (ep >= 0) p->hash ^= z_ep[ep & 7];
        p->ep = -1; p->side ^= 8; p->hash ^= z_side;
        int v = -alphabeta(s, depth - 3, -beta, -beta + 1, ply + 1, 0);
        p->side ^= 8; p->ep = ep; p->hash = h;
        if (s->stop && s->depth > 0) return 0;
        if (v >= beta) return beta;
    }
    int *mv = s->moves[ply], *od = s->order[ply], n = pseudo(p, mv, 0), legal = 0, best = -MATE - 1, bm = 0, a0 = alpha;
    for (int i = 0; i < n; i++) {
        int m = mv[i], c = capture_order(p, m);
        od[i] = m == first ? 10000000 : c ? c : m == s->killer[ply][0] ? 900000 : m == s->killer[ply][1] ? 800000
            : s->hist[p->b[FROM(m)]][TO(m)];
    }
    for (int i = 0; i < n; i++) {
        int m = pick(mv, od, n, i), calm = !p->b[TO(m)] && !PROMO(m) && FLAG(m) != F_EP;
        struct undo u;
        if (!make(p, m, &u)) continue;
        legal++;
        int v;
        if (legal == 1) v = -alphabeta(s, depth - 1, -beta, -alpha, ply + 1, 1);
        else {
            int less = depth >= 3 && legal > 4 && calm && !check && !in_check(p) ? 1 + (legal > 12) : 0;
            v = -alphabeta(s, depth - 1 - less, -alpha - 1, -alpha, ply + 1, 1);
            if (v > alpha && (less || v < beta)) v = -alphabeta(s, depth - 1, -beta, -alpha, ply + 1, 1);
        }
        unmake(p, &u);
        if (s->stop && s->depth > 0) return 0;
        if (v > best) {
            best = v; bm = m;
            if (ply == 0) { s->best = m; s->score = v; }
        }
        if (v > alpha) alpha = v;
        if (alpha >= beta) {
            if (calm) {
                if (s->killer[ply][0] != m) { s->killer[ply][1] = s->killer[ply][0]; s->killer[ply][0] = m; }
                int *h = &s->hist[p->b[FROM(m)]][TO(m)];
                if ((*h += depth * depth) > 700000) *h /= 2;
            }
            break;
        }
    }
    if (!legal) return check ? -MATE + ply : 0;
    int v = best;
    if (v > MATE - 1000) v += ply; else if (v < -MATE + 1000) v -= ply;
    *t = (struct tt){ p->hash, bm, (int16_t)v, (int8_t)depth, best >= beta ? LOWER : best > a0 ? EXACT : UPPER };
    return best;
}

static void read_pv(struct search *s)
{
    struct pos p = s->p;
    int m = s->best;
    s->npv = 0;
    while (m && s->npv < 12) {
        int mv[MAXMOVES], n = pseudo(&p, mv, 0), ok = 0;
        struct undo u;
        for (int i = 0; i < n; i++) if (mv[i] == m) ok = 1;
        if (!ok || !make(&p, m, &u)) break;
        s->pv[s->npv++] = m;
        struct tt *t = &s->tt[p.hash & (TT_SIZE - 1)];
        m = t->key == p.hash ? t->move : 0;
    }
}

static void *run(void *arg)
{
    struct search *s = arg;
    int legal = 0, mv[MAXMOVES], n = pseudo(&s->p, mv, 0);
    struct undo u;
    for (int i = 0; i < n; i++) if (make(&s->p, mv[i], &u)) { unmake(&s->p, &u); legal++; }
    s->start = now_ms();
    if (legal) for (int d = 1; d <= s->max_depth; d++) {
        alphabeta(s, d, -MATE - 1, MATE + 1, 0, 0);
        if (s->stop && s->depth > 0) break;
        s->depth = d;
        if (abs(s->score) > MATE - 1000 && MATE - abs(s->score) <= d) break;   /* that mate is the shortest */
        if (s->stop) break;
        if (legal == 1 && s->ms > 0 && d >= 4) break;
    }
    read_pv(s);
    s->done = 1;
    return NULL;
}

/* ---- Lua ------------------------------------------------------------------- */
static long opt(lua_State *L, int t, const char *name, long def)
{
    lua_getfield(L, t, name);
    long v = lua_isnil(L, -1) ? def : (long)luaL_checknumber(L, -1);
    lua_pop(L, 1);
    return v;
}

static void read_fen(lua_State *L, struct pos *p)
{
    const char *e = set_fen(p, luaL_checkstring(L, 1));
    if (e) luaL_error(L, "bad FEN: %s", e);
}

static int l_search(lua_State *L)
{
    struct pos p;
    read_fen(L, &p);
    if (lua_isnoneornil(L, 2)) { lua_settop(L, 1); lua_newtable(L); }
    luaL_checktype(L, 2, LUA_TTABLE);
    struct search **ud = lua_newuserdatauv(L, sizeof *ud, 0);
    *ud = NULL;
    luaL_setmetatable(L, TYPE);
    struct search *s = calloc(1, sizeof *s);
    if (!s || !(s->tt = calloc(TT_SIZE, sizeof *s->tt))) { free(s); return luaL_error(L, "out of memory"); }
    *ud = s;
    s->joined = 1;                          /* no thread yet, if an option is wrong */
    s->p = p;
    s->ms = opt(L, 2, "ms", 0);
    s->max_nodes = opt(L, 2, "nodes", 0);
    s->max_depth = (int)opt(L, 2, "depth", s->ms || s->max_nodes ? 40 : 6);
    if (s->max_depth < 1) s->max_depth = 1;
    if (s->max_depth > 40) s->max_depth = 40;
    s->noise = (int)opt(L, 2, "noise", 0);
    if (s->noise < 0) s->noise = 0;
    s->seed = (uint64_t)opt(L, 2, "seed", 1);
    if (lua_getfield(L, 2, "past") == LUA_TTABLE) {
        lua_Integer n = luaL_len(L, -1), from = n > 127 ? n - 127 : 0;
        for (lua_Integer i = from + 1; i <= n; i++) {
            lua_geti(L, -1, i);
            s->path[s->past++] = (uint64_t)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, STACK);
    int e = pthread_create(&s->thread, &a, run, s);
    pthread_attr_destroy(&a);
    if (e) return luaL_error(L, "no thread for the search (error %d)", e);
    s->joined = 0;
    return 1;
}

static struct search *self(lua_State *L)
{
    struct search *s = *(struct search **)luaL_checkudata(L, 1, TYPE);
    if (!s) luaL_error(L, "the search is closed");
    return s;
}

static int result(lua_State *L, struct search *s)
{
    if (!s->joined) { pthread_join(s->thread, NULL); s->joined = 1; }
    lua_newtable(L);
    if (s->best) { lua_pushinteger(L, s->best); lua_setfield(L, -2, "move"); }
    lua_pushinteger(L, s->score); lua_setfield(L, -2, "score");
    lua_pushinteger(L, s->depth); lua_setfield(L, -2, "depth");
    lua_pushinteger(L, s->nodes); lua_setfield(L, -2, "nodes");
    lua_createtable(L, s->npv, 0);
    for (int i = 0; i < s->npv; i++) { lua_pushinteger(L, s->pv[i]); lua_seti(L, -2, i + 1); }
    lua_setfield(L, -2, "pv");
    return 1;
}

static int l_poll(lua_State *L)
{
    struct search *s = self(L);
    return s->done ? result(L, s) : 0;
}
static int l_wait(lua_State *L) { return result(L, self(L)); }
static int l_stop(lua_State *L) { self(L)->stop = 1; return 0; }
static int l_gc(lua_State *L)
{
    struct search **ud = luaL_checkudata(L, 1, TYPE), *s = *ud;
    if (s) {
        s->stop = 1;
        if (!s->joined) pthread_join(s->thread, NULL);
        free(s->tt);
        free(s);
        *ud = NULL;
    }
    return 0;
}

static uint64_t perft(struct pos *p, int depth, int *buf)
{
    if (depth == 0) return 1;
    int n = pseudo(p, buf, 0);
    uint64_t total = 0;
    for (int i = 0; i < n; i++) {
        struct undo u;
        if (!make(p, buf[i], &u)) continue;
        total += perft(p, depth - 1, buf + MAXMOVES);
        unmake(p, &u);
    }
    return total;
}

static int l_perft(lua_State *L)
{
    struct pos p;
    read_fen(L, &p);
    int d = (int)luaL_checkinteger(L, 2);
    luaL_argcheck(L, d >= 0 && d <= 10, 2, "0 to 10");
    int *buf = lua_newuserdatauv(L, sizeof(int) * MAXMOVES * (size_t)(d + 1), 0);
    lua_pushinteger(L, (lua_Integer)perft(&p, d, buf));
    return 1;
}

/* the legal moves, in the order chess.lua has them */
static int l_moves(lua_State *L)
{
    struct pos p;
    struct undo u;
    read_fen(L, &p);
    int *mv = lua_newuserdatauv(L, sizeof(int) * MAXMOVES, 0), n = pseudo(&p, mv, 0), k = 0;
    lua_newtable(L);
    for (int i = 0; i < n; i++) if (make(&p, mv[i], &u)) {
        unmake(&p, &u);
        lua_pushinteger(L, mv[i]);
        lua_seti(L, -2, ++k);
    }
    return 1;
}

static int l_eval(lua_State *L)
{
    struct pos p;
    read_fen(L, &p);
    lua_pushinteger(L, evaluate(&p));
    lua_pushinteger(L, (lua_Integer)p.hash);
    return 2;
}

int luaopen_chesscore(lua_State *L)
{
    static const luaL_Reg methods[] = {
        { "poll", l_poll }, { "wait", l_wait }, { "stop", l_stop }, { "close", l_gc }, { NULL, NULL },
    };
    static const luaL_Reg funcs[] = {
        { "search", l_search }, { "perft", l_perft }, { "moves", l_moves }, { "eval", l_eval }, { NULL, NULL },
    };
    rules_init();
    luaL_newmetatable(L, TYPE);
    luaL_setfuncs(L, methods, 0);
    lua_pushcfunction(L, l_gc); lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, l_gc); lua_setfield(L, -2, "__close");
    lua_pushvalue(L, -1); lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "1.0");
    lua_setfield(L, -2, "_VERSION");
    return 1;
}
