/*
 * fbx.c - the FBX loader: binary FBX (any version, zlib-packed arrays
 * included) and ASCII FBX (7.x, and 6.1's plain lists), read into one
 * tree of nodes; then the meshes, their models' transforms, materials
 * (diffuse colour, opacity) and diffuse textures (files, or embedded).
 *
 * Static meshes only: skinning and animation curves are not applied.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <zlib.h>
#include "mesh.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- the node tree ---- */

struct fprop {
    char type;                  /* FBX's: Y C I L F D S R, or 'a' for any array */
    int64_t i;
    double d;
    char *s;                    /* S and R: the bytes, NUL-terminated */
    uint32_t slen;
    double *arr;                /* arrays, whatever their element type */
    size_t n;
};

struct fnode {
    char *name;
    struct fprop *props;
    int nprops, propcap;
    struct fnode *kids;
    int nkids, kidcap;
};

static void node_free(struct fnode *n)
{
    for (int i = 0; i < n->nprops; i++) {
        free(n->props[i].s);
        free(n->props[i].arr);
    }
    free(n->props);
    for (int i = 0; i < n->nkids; i++)
        node_free(&n->kids[i]);
    free(n->kids);
    free(n->name);
}

/* Arrays grow by half again, so a long list costs linear time. */
static int grow(void **arr, int n, int *cap, size_t elem)
{
    if (n < *cap)
        return 0;
    if (n >= (1 << 28))
        return -1;
    int c = *cap ? *cap + *cap / 2 + 4 : 4;
    void *a = realloc(*arr, (size_t)c * elem);
    if (!a)
        return -1;
    *arr = a;
    *cap = c;
    return 0;
}

static struct fprop *add_prop(struct fnode *n)
{
    if (grow((void **)&n->props, n->nprops, &n->propcap, sizeof *n->props) < 0)
        return NULL;
    struct fprop *p = &n->props[n->nprops++];
    memset(p, 0, sizeof *p);
    return p;
}

static int add_kid(struct fnode *n, const struct fnode *k)
{
    if (grow((void **)&n->kids, n->nkids, &n->kidcap, sizeof *n->kids) < 0)
        return -1;
    n->kids[n->nkids++] = *k;
    return 0;
}

/* A double as an index: -1 unless it is a whole number in 0..max-1
   (NaN and huge values included), so no cast is out of range. */
static long long d_index(double x, long long max)
{
    if (!(x >= 0) || !(x < (double)max))
        return -1;
    return (long long)x;
}

/* A double as an int64, clamped (NaN: 0). */
static int64_t d_to_i64(double x)
{
    if (!(x == x))
        return 0;
    if (x >= 9.2e18)
        return INT64_MAX;
    if (x <= -9.2e18)
        return INT64_MIN;
    return (int64_t)x;
}

static char *dupn(const char *s, size_t n)
{
    char *d = malloc(n + 1);
    if (d) {
        memcpy(d, s, n);
        d[n] = 0;
    }
    return d;
}

/* ---- binary FBX ---- */

struct brd {
    const unsigned char *d;
    size_t len, pos;
    int v64;
    int bad;
};

static uint64_t b_u(struct brd *r, int bytes)
{
    if (r->pos + bytes > r->len) {
        r->bad = 1;
        r->pos = r->len;
        return 0;
    }
    uint64_t v = 0;
    for (int i = bytes - 1; i >= 0; i--)
        v = v << 8 | r->d[r->pos + i];
    r->pos += bytes;
    return v;
}

static int b_prop(struct brd *r, struct fnode *n)
{
    struct fprop *p = add_prop(n);
    if (!p)
        return -1;
    char t = (char)b_u(r, 1);
    p->type = t;
    uint64_t u;
    switch (t) {
    case 'Y': p->i = (int16_t)b_u(r, 2); p->d = (double)p->i; break;
    case 'C': p->i = (uint8_t)b_u(r, 1); p->d = (double)p->i; break;
    case 'I': p->i = (int32_t)b_u(r, 4); p->d = (double)p->i; break;
    case 'L': p->i = (int64_t)b_u(r, 8); p->d = (double)p->i; break;
    case 'F': {
        uint32_t w = (uint32_t)b_u(r, 4);
        float f;
        memcpy(&f, &w, 4);
        p->d = f;
        p->i = d_to_i64(f);
        break;
    }
    case 'D':
        u = b_u(r, 8);
        memcpy(&p->d, &u, 8);
        p->i = d_to_i64(p->d);
        break;
    case 'S':
    case 'R': {
        uint32_t l = (uint32_t)b_u(r, 4);
        if (r->bad || l > r->len - r->pos)
            return -1;
        p->s = dupn((const char *)r->d + r->pos, l);
        p->slen = l;
        r->pos += l;
        if (!p->s)
            return -1;
        break;
    }
    case 'f': case 'd': case 'l': case 'i': case 'b': {
        uint32_t count = (uint32_t)b_u(r, 4), enc = (uint32_t)b_u(r, 4),
                 clen = (uint32_t)b_u(r, 4);
        int es = (t == 'd' || t == 'l') ? 8 : (t == 'b') ? 1 : 4;
        if (r->bad || count > (1u << 28) || clen > r->len - r->pos)
            return -1;
        size_t raw = (size_t)count * es;
        /* sizes the data cannot have: plain data is exactly raw bytes;
           zlib packs at most about 1032 to 1 */
        if ((enc == 0 && clen != raw) || (enc == 1 && raw > (size_t)clen * 1032) || enc > 1)
            return -1;
        const unsigned char *src = r->d + r->pos;
        unsigned char *buf = NULL;
        if (enc == 1) {
            buf = malloc(raw ? raw : 1);
            if (!buf)
                return -1;
            uLongf dl = raw;
            if (uncompress(buf, &dl, src, clen) != Z_OK || dl != raw) {
                free(buf);
                return -1;
            }
            src = buf;
        }
        r->pos += clen;
        p->type = 'a';
        p->n = count;
        p->arr = malloc((count ? count : 1) * sizeof(double));
        if (!p->arr) { free(buf); return -1; }
        for (uint32_t k = 0; k < count; k++) {
            const unsigned char *e = src + (size_t)k * es;
            switch (t) {
            case 'f': { float f; memcpy(&f, e, 4); p->arr[k] = f; break; }
            case 'd': memcpy(&p->arr[k], e, 8); break;
            case 'l': { int64_t v; memcpy(&v, e, 8); p->arr[k] = (double)v; break; }
            case 'i': { int32_t v; memcpy(&v, e, 4); p->arr[k] = v; break; }
            default: p->arr[k] = e[0]; break;
            }
        }
        free(buf);
        break;
    }
    default:
        return -1;
    }
    return r->bad ? -1 : 0;
}

/* 1: a node, 0: the null record that ends a list, -1: damaged. A node
   lies wholly inside its parent (which ends at parent_end), and its
   properties take exactly proplen bytes: so nothing is read twice. */
static int b_node(struct brd *r, struct fnode *n, int depth, uint64_t parent_end)
{
    memset(n, 0, sizeof *n);
    int w = r->v64 ? 8 : 4;
    uint64_t end = b_u(r, w), nprops = b_u(r, w), proplen = b_u(r, w);
    unsigned namelen = (unsigned)b_u(r, 1);
    if (r->bad)
        return -1;
    if (end == 0)
        return 0;
    if (end > parent_end || end < r->pos || depth > 64 || namelen > end - r->pos)
        return -1;
    n->name = dupn((const char *)r->d + r->pos, namelen);
    if (!n->name)
        return -1;
    r->pos += namelen;
    size_t props_at = r->pos;
    if (proplen > end - props_at || nprops > proplen)    /* each takes a byte at least */
        goto bad;
    for (uint64_t i = 0; i < nprops; i++)
        if (b_prop(r, n) < 0)
            goto bad;
    if (r->pos != props_at + proplen)
        goto bad;
    while (r->pos < end) {
        struct fnode k;
        int rc = b_node(r, &k, depth + 1, end);
        if (rc < 0)
            goto bad;
        if (rc == 0)
            break;
        if (add_kid(n, &k) < 0) {
            node_free(&k);
            goto bad;
        }
    }
    r->pos = end;
    return 1;
bad:
    node_free(n);
    memset(n, 0, sizeof *n);
    return -1;
}

static int parse_binary(const unsigned char *d, size_t len, struct fnode *root)
{
    if (len < 27)
        return -1;
    uint32_t version = d[23] | d[24] << 8 | d[25] << 16 | (uint32_t)d[26] << 24;
    struct brd r = { d, len, 27, version >= 7500, 0 };
    while (r.pos < len) {
        struct fnode k;
        int rc = b_node(&r, &k, 0, len);
        if (rc <= 0)
            return rc < 0 && root->nkids == 0 ? -1 : 0;  /* the footer follows the last */
        if (add_kid(root, &k) < 0) {
            node_free(&k);
            return -1;
        }
    }
    return 0;
}

/* ---- ASCII FBX ---- */

struct ard {
    const char *s;
    size_t len, pos;
};

static void a_skip(struct ard *r)
{
    while (r->pos < r->len) {
        char c = r->s[r->pos];
        if (c == ';') {
            while (r->pos < r->len && r->s[r->pos] != '\n')
                r->pos++;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            r->pos++;
        } else {
            break;
        }
    }
}

static int is_ident(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '|' || c == '-' || c == '.';
}

/* The length of the identifier at pos (0 if none). */
static size_t a_ident(struct ard *r)
{
    size_t n = 0;
    while (r->pos + n < r->len && is_ident(r->s[r->pos + n]))
        n++;
    return n;
}

/* An identifier followed by ':' (a node's name)? */
static int a_name_ahead(struct ard *r)
{
    size_t n = a_ident(r);
    if (n == 0)
        return 0;
    size_t p = r->pos + n;
    while (p < r->len && (r->s[p] == ' ' || r->s[p] == '\t'))
        p++;
    return p < r->len && r->s[p] == ':';
}

static int a_number(struct ard *r, double *d, int64_t *i, int *isint)
{
    const char *s = r->s + r->pos;
    char *e;
    *d = strtod(s, &e);
    if (e == s)
        return -1;
    *isint = 1;
    for (const char *p = s; p < e; p++)
        if (*p == '.' || *p == 'e' || *p == 'E' || *p == 'n' || *p == 'N' || *p == 'i')
            *isint = 0;
    *i = *isint ? strtoll(s, NULL, 10) : d_to_i64(*d);
    r->pos += e - s;
    return 0;
}

static int a_value(struct ard *r, struct fnode *n)
{
    char c = r->s[r->pos];
    struct fprop *p = add_prop(n);
    if (!p)
        return -1;
    if (c == '"') {
        size_t st = ++r->pos;
        while (r->pos < r->len && r->s[r->pos] != '"')
            r->pos++;
        p->type = 'S';
        p->s = dupn(r->s + st, r->pos - st);
        p->slen = (uint32_t)(r->pos - st);
        if (r->pos < r->len)
            r->pos++;
        return p->s ? 0 : -1;
    }
    if (c == '*') {                     /* *N { a: x,y,... } */
        r->pos++;
        double cnt;
        int64_t ic;
        int isint;
        /* each value takes a character at least: a count past the file's
           end is damage, not a reason to allocate */
        if (a_number(r, &cnt, &ic, &isint) < 0 || ic < 0 || ic > (1 << 28) ||
            (uint64_t)ic > r->len - r->pos)
            return -1;
        a_skip(r);
        if (r->pos >= r->len || r->s[r->pos] != '{')
            return -1;
        r->pos++;
        a_skip(r);
        size_t il = a_ident(r);
        r->pos += il;
        a_skip(r);
        if (r->pos < r->len && r->s[r->pos] == ':')
            r->pos++;
        p->type = 'a';
        p->arr = malloc((ic ? ic : 1) * sizeof(double));
        if (!p->arr)
            return -1;
        for (;;) {
            a_skip(r);
            if (r->pos >= r->len)
                return -1;
            if (r->s[r->pos] == '}') {
                r->pos++;
                break;
            }
            if (r->s[r->pos] == ',') {
                r->pos++;
                continue;
            }
            double v;
            int64_t iv;
            if (a_number(r, &v, &iv, &isint) < 0)
                return -1;
            if ((int64_t)p->n < ic)
                p->arr[p->n++] = v;
        }
        return 0;
    }
    if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.') {
        int isint;
        if (a_number(r, &p->d, &p->i, &isint) < 0)
            return -1;
        p->type = isint ? 'L' : 'D';
        return 0;
    }
    size_t l = a_ident(r);              /* a bare word: T, Y, W, ... */
    if (l == 0)
        return -1;
    p->type = 'S';
    p->s = dupn(r->s + r->pos, l);
    p->slen = (uint32_t)l;
    r->pos += l;
    return p->s ? 0 : -1;
}

static int value_start(struct ard *r)
{
    if (r->pos >= r->len)
        return 0;
    char c = r->s[r->pos];
    if (c == '"' || c == '*' || c == '-' || c == '+' || c == '.' || (c >= '0' && c <= '9'))
        return 1;
    return a_ident(r) > 0 && !a_name_ahead(r);
}

/* The lists FBX 6 writes as many plain values become one array. */
static void a_collect(struct fnode *n)
{
    static const char *lists[] = { "Vertices", "PolygonVertexIndex", "Normals", "NormalsIndex",
                                   "NormalIndex", "UV", "UVIndex", "Materials", NULL };
    int listy = 0;
    for (int i = 0; lists[i]; i++)
        listy |= strcmp(n->name, lists[i]) == 0;
    if (!listy || n->nprops == 0 || n->props[0].type == 'a')
        return;
    double *a = malloc(n->nprops * sizeof(double));
    if (!a)
        return;
    int k = 0;
    for (int i = 0; i < n->nprops; i++)
        if (n->props[i].type == 'L' || n->props[i].type == 'D')
            a[k++] = n->props[i].d;
    for (int i = 0; i < n->nprops; i++) {
        free(n->props[i].s);
        free(n->props[i].arr);
    }
    n->nprops = 1;
    memset(&n->props[0], 0, sizeof n->props[0]);
    n->props[0].type = 'a';
    n->props[0].arr = a;
    n->props[0].n = k;
}

static int a_nodes(struct ard *r, struct fnode *parent, int depth)
{
    if (depth > 64)
        return -1;
    for (;;) {
        a_skip(r);
        if (r->pos >= r->len || r->s[r->pos] == '}')
            return 0;
        size_t l = a_ident(r);
        if (l == 0) {
            r->pos++;                   /* something unknown: step over it */
            continue;
        }
        struct fnode k;
        memset(&k, 0, sizeof k);
        k.name = dupn(r->s + r->pos, l);
        if (!k.name)
            return -1;
        r->pos += l;
        a_skip(r);
        if (r->pos < r->len && r->s[r->pos] == ':')
            r->pos++;
        a_skip(r);
        if (value_start(r)) {
            for (;;) {
                if (a_value(r, &k) < 0) {
                    node_free(&k);
                    return -1;
                }
                a_skip(r);
                if (r->pos < r->len && r->s[r->pos] == ',') {
                    r->pos++;
                    a_skip(r);
                    if (!value_start(r))
                        break;
                    continue;
                }
                break;
            }
        }
        a_skip(r);
        if (r->pos < r->len && r->s[r->pos] == '{') {
            r->pos++;
            if (a_nodes(r, &k, depth + 1) < 0) {
                node_free(&k);
                return -1;
            }
            if (r->pos < r->len && r->s[r->pos] == '}')
                r->pos++;
        }
        a_collect(&k);
        if (add_kid(parent, &k) < 0) {
            node_free(&k);
            return -1;
        }
    }
}

/* ---- reading the tree ---- */

static struct fnode *kid(struct fnode *n, const char *name)
{
    if (!n)
        return NULL;
    for (int i = 0; i < n->nkids; i++)
        if (n->kids[i].name && strcmp(n->kids[i].name, name) == 0)
            return &n->kids[i];
    return NULL;
}

static const char *pstr(struct fnode *n, int i)
{
    if (!n || i >= n->nprops || !n->props[i].s)
        return "";
    return n->props[i].s;
}

static int64_t pid(struct fnode *n, int i)
{
    if (!n || i >= n->nprops)
        return 0;
    char t = n->props[i].type;
    return (t == 'L' || t == 'I' || t == 'Y' || t == 'C') ? n->props[i].i : 0;
}

static const double *parr(struct fnode *n, size_t *count)
{
    *count = 0;
    if (!n)
        return NULL;
    for (int i = 0; i < n->nprops; i++)
        if (n->props[i].type == 'a') {
            *count = n->props[i].n;
            return n->props[i].arr;
        }
    return NULL;
}

/* A property of an object (Properties70's P, or Properties60's Property):
   its numbers, at most max of them. The count, or 0 if it is not there. */
static int objprop(struct fnode *obj, const char *name, double *out, int max)
{
    struct fnode *ps = kid(obj, "Properties70");
    if (!ps)
        ps = kid(obj, "Properties60");
    if (!ps)
        return 0;
    for (int i = 0; i < ps->nkids; i++) {
        struct fnode *p = &ps->kids[i];
        if (strcmp(pstr(p, 0), name) != 0)
            continue;
        int k = 0;
        for (int j = 1; j < p->nprops && k < max; j++) {
            char t = p->props[j].type;
            if (t == 'L' || t == 'I' || t == 'Y' || t == 'C' || t == 'F' || t == 'D')
                out[k++] = p->props[j].d;
        }
        return k;
    }
    return 0;
}

/* "Cube\0\1Model" (binary) or "Model::Cube" (ASCII) -> "Cube" */
static void object_name(struct fnode *n, int idx, char *out, size_t sz)
{
    const char *s = pstr(n, idx);
    const char *c = strstr(s, "::");
    if (c)
        s = c + 2;
    snprintf(out, sz, "%s", s);
}

/* ---- matrices: column-major, as GL ---- */

static void m_ident(double *m)
{
    memset(m, 0, 16 * sizeof(double));
    m[0] = m[5] = m[10] = m[15] = 1;
}

static void m_mul(const double *a, const double *b, double *out)
{
    double r[16];
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            double s = 0;
            for (int k = 0; k < 4; k++)
                s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    memcpy(out, r, sizeof r);
}

/* Euler angles in degrees, in FBX's RotationOrder: 0 XYZ (X applied first,
   the default), 1 XZY, 2 YZX, 3 YXZ, 4 ZXY, 5 ZYX; 6 (spheric XYZ) and
   anything else as XYZ. */
static void m_euler_order(const double *deg, int order, double *m)
{
    static const char seq[6][3] = {
        { 0, 1, 2 }, { 0, 2, 1 }, { 1, 2, 0 }, { 1, 0, 2 }, { 2, 0, 1 }, { 2, 1, 0 },
    };
    double r[3][16];
    for (int i = 0; i < 3; i++)
        m_ident(r[i]);
    double a = deg[0] * M_PI / 180, b = deg[1] * M_PI / 180, c = deg[2] * M_PI / 180;
    r[0][5] = cos(a); r[0][6] = sin(a); r[0][9] = -sin(a); r[0][10] = cos(a);
    r[1][0] = cos(b); r[1][2] = -sin(b); r[1][8] = sin(b); r[1][10] = cos(b);
    r[2][0] = cos(c); r[2][1] = sin(c); r[2][4] = -sin(c); r[2][5] = cos(c);
    if (order < 0 || order > 5)
        order = 0;
    /* the first axis is applied first: rightmost in the product */
    m_ident(m);
    for (int i = 0; i < 3; i++)
        m_mul(r[(int)seq[order][i]], m, m);
}

static void m_euler(const double *deg, double *m)
{
    m_euler_order(deg, 0, m);
}

static void m_translate(double *m, double x, double y, double z)
{
    double t[16];
    m_ident(t);
    t[12] = x; t[13] = y; t[14] = z;
    m_mul(m, t, m);
}

/* m = m * transpose(rotation r): a rotation's inverse */
static void m_mul_inv_rot(double *m, const double *r)
{
    double t[16];
    m_ident(t);
    for (int c = 0; c < 3; c++)
        for (int row = 0; row < 3; row++)
            t[c * 4 + row] = r[row * 4 + c];
    m_mul(m, t, m);
}

static void m_trs(const double *t, const double *r, const double *pre, const double *s,
                  double *m)
{
    double T[16], R[16], P[16], S[16], x[16];
    m_ident(T);
    T[12] = t[0]; T[13] = t[1]; T[14] = t[2];
    m_euler(r, R);
    m_euler(pre, P);
    m_ident(S);
    S[0] = s[0]; S[5] = s[1]; S[10] = s[2];
    m_mul(T, P, x);
    m_mul(x, R, x);
    m_mul(x, S, m);
}

/* ---- the scene ---- */

struct conn {
    int64_t child, parent;
    char prop[48];
};

struct scene {
    struct fnode *objects;
    struct conn *conns;
    int nconns;
    char dir[MESH_PATH_MAX];
};

static struct fnode *object_by_id(struct scene *sc, int64_t id, const char *kind)
{
    if (!sc->objects || id == 0)
        return NULL;
    for (int i = 0; i < sc->objects->nkids; i++) {
        struct fnode *o = &sc->objects->kids[i];
        if (pid(o, 0) == id && (!kind || strcmp(o->name, kind) == 0))
            return o;
    }
    return NULL;
}

/* A model's local transform, FBX's whole chain:
     T * Roff * Rp * Rpre * R * Rpost^-1 * Rp^-1 * Soff * Sp * S * Sp^-1
   R in the model's RotationOrder; the pre- and post-rotation always XYZ. */
static void model_local(struct fnode *mdl, double *m)
{
    double t[3] = { 0, 0, 0 }, r[3] = { 0, 0, 0 }, pre[3] = { 0, 0, 0 },
           post[3] = { 0, 0, 0 }, s[3] = { 1, 1, 1 }, roff[3] = { 0, 0, 0 },
           rp[3] = { 0, 0, 0 }, soff[3] = { 0, 0, 0 }, sp[3] = { 0, 0, 0 }, ord = 0;
    objprop(mdl, "Lcl Translation", t, 3);
    objprop(mdl, "Lcl Rotation", r, 3);
    objprop(mdl, "Lcl Scaling", s, 3);
    objprop(mdl, "PreRotation", pre, 3);
    objprop(mdl, "PostRotation", post, 3);
    objprop(mdl, "RotationOffset", roff, 3);
    objprop(mdl, "RotationPivot", rp, 3);
    objprop(mdl, "ScalingOffset", soff, 3);
    objprop(mdl, "ScalingPivot", sp, 3);
    objprop(mdl, "RotationOrder", &ord, 1);

    double R[16], P[16], Q[16], S[16];
    m_euler_order(r, (int)ord, R);
    m_euler(pre, P);
    m_euler(post, Q);
    m_ident(S);
    S[0] = s[0]; S[5] = s[1]; S[10] = s[2];

    m_ident(m);
    m_translate(m, t[0] + roff[0] + rp[0], t[1] + roff[1] + rp[1], t[2] + roff[2] + rp[2]);
    m_mul(m, P, m);
    m_mul(m, R, m);
    m_mul_inv_rot(m, Q);
    m_translate(m, soff[0] + sp[0] - rp[0], soff[1] + sp[1] - rp[1], soff[2] + sp[2] - rp[2]);
    m_mul(m, S, m);
    m_translate(m, -sp[0], -sp[1], -sp[2]);
}

static void model_world(struct scene *sc, struct fnode *mdl, double *m, int depth)
{
    model_local(mdl, m);
    if (depth > 32)
        return;
    int64_t id = pid(mdl, 0);
    for (int i = 0; i < sc->nconns; i++) {
        if (sc->conns[i].child != id || sc->conns[i].prop[0])
            continue;
        struct fnode *parent = object_by_id(sc, sc->conns[i].parent, "Model");
        if (parent) {
            double pm[16];
            model_world(sc, parent, pm, depth + 1);
            m_mul(pm, m, m);
            return;
        }
    }
}

struct layer {
    const double *data, *index;
    size_t n, nindex;
    int map;                    /* 0 by polygon vertex, 1 by vertex, 2 by polygon, 3 all same */
    int comps;
};

static int layer_get(struct fnode *geo, const char *elem, const char *dataname,
                     const char *idxname, const char *idxname2, int comps, struct layer *l)
{
    memset(l, 0, sizeof *l);
    struct fnode *e = kid(geo, elem);
    if (!e)
        return 0;
    l->data = parr(kid(e, dataname), &l->n);
    if (!l->data)
        return 0;
    const char *map = pstr(kid(e, "MappingInformationType"), 0);
    const char *ref = pstr(kid(e, "ReferenceInformationType"), 0);
    if (strcmp(map, "ByPolygonVertex") == 0) l->map = 0;
    else if (strcmp(map, "ByVertice") == 0 || strcmp(map, "ByVertex") == 0) l->map = 1;
    else if (strcmp(map, "ByPolygon") == 0) l->map = 2;
    else if (strcmp(map, "AllSame") == 0) l->map = 3;
    else {
        memset(l, 0, sizeof *l);        /* a mapping we do not know: no layer */
        return 0;
    }
    if (strcmp(ref, "Direct") != 0) {
        l->index = parr(kid(e, idxname), &l->nindex);
        if (!l->index && idxname2)
            l->index = parr(kid(e, idxname2), &l->nindex);
    }
    l->comps = comps;
    return 1;
}

static const double *layer_at(const struct layer *l, size_t k, size_t v, size_t p)
{
    if (!l->data || l->comps <= 0)
        return NULL;
    size_t j = l->map == 0 ? k : l->map == 1 ? v : l->map == 2 ? p : 0;
    if (l->index) {
        if (j >= l->nindex)
            return NULL;
        long long x = d_index(l->index[j], (long long)(l->n / l->comps));
        if (x < 0)
            return NULL;
        j = (size_t)x;
    }
    if (j >= l->n / l->comps)
        return NULL;
    return l->data + j * l->comps;
}

/* A material's look: diffuse colour, opacity and its diffuse texture. */
static void material_look(struct scene *sc, struct fnode *mat, float color[4], char *tex,
                          size_t texsz, unsigned char **texdata, size_t *texlen)
{
    color[0] = color[1] = color[2] = 0.8f;
    color[3] = 1;
    tex[0] = 0;
    *texdata = NULL;
    *texlen = 0;
    if (!mat)
        return;
    double c[4];
    if (objprop(mat, "DiffuseColor", c, 3) == 3 || objprop(mat, "Diffuse", c, 3) == 3)
        for (int k = 0; k < 3; k++)
            color[k] = (float)c[k];
    if (objprop(mat, "Opacity", c, 1) == 1 && c[0] > 0)
        color[3] = (float)(c[0] > 1 ? 1 : c[0]);

    int64_t mid = pid(mat, 0);
    struct fnode *texnode = NULL;
    for (int pass = 0; pass < 2 && !texnode; pass++)
        for (int i = 0; i < sc->nconns && !texnode; i++) {
            struct conn *cn = &sc->conns[i];
            if (cn->parent != mid)
                continue;
            if (pass == 0 && !strstr(cn->prop, "Diffuse") && !strstr(cn->prop, "baseColor") &&
                !strstr(cn->prop, "Base Color"))
                continue;
            texnode = object_by_id(sc, cn->child, "Texture");
        }
    if (!texnode)
        return;
    const char *names[] = { pstr(kid(texnode, "RelativeFilename"), 0),
                            pstr(kid(texnode, "FileName"), 0),
                            pstr(kid(texnode, "Filename"), 0) };
    for (int i = 0; i < 3; i++)
        if (names[i][0] && mesh_find_file(sc->dir, names[i], tex, texsz))
            return;
    /* not on disk: the file's own copy, in a Video object */
    int64_t tid = pid(texnode, 0);
    for (int i = 0; i < sc->nconns; i++) {
        if (sc->conns[i].parent != tid)
            continue;
        struct fnode *video = object_by_id(sc, sc->conns[i].child, "Video");
        struct fnode *content = kid(video, "Content");
        if (content && content->nprops > 0 && content->props[0].type == 'R' &&
            content->props[0].slen > 0) {
            *texdata = malloc(content->props[0].slen);
            if (*texdata) {
                memcpy(*texdata, content->props[0].s, content->props[0].slen);
                *texlen = content->props[0].slen;
            }
            return;
        }
        const char *vn = pstr(kid(video, "RelativeFilename"), 0);
        if (vn[0] && mesh_find_file(sc->dir, vn, tex, texsz))
            return;
    }
}

static void xform_point(const double *m, const double *p, float *out)
{
    for (int r = 0; r < 3; r++)
        out[r] = (float)(m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]);
}

/* The cofactors of the 3x3 part: the inverse transpose times the
   determinant, which keeps normals right under any scaling and turns them
   with the faces' order when the model is mirrored. */
static void normal_matrix(const double *m, double *n)
{
    double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6],
           i = m[10];
    /* n is row-major 3x3: n[r*3+c] */
    n[0] = e * i - f * h; n[1] = -(d * i - f * g); n[2] = d * h - e * g;
    n[3] = -(b * i - c * h); n[4] = a * i - c * g; n[5] = -(a * h - b * g);
    n[6] = b * f - c * e; n[7] = -(a * f - c * d); n[8] = a * e - b * d;
}

static void xform_normal(const double *n, const double *v, float *out)
{
    double x = n[0] * v[0] + n[1] * v[1] + n[2] * v[2];
    double y = n[3] * v[0] + n[4] * v[1] + n[5] * v[2];
    double z = n[6] * v[0] + n[7] * v[1] + n[8] * v[2];
    double l = sqrt(x * x + y * y + z * z);
    if (l > 0) { x /= l; y /= l; z /= l; }
    out[0] = (float)x; out[1] = (float)y; out[2] = (float)z;
}

/* One geometry, placed by matrix m, with the model's materials. */
static int emit_geometry(struct scene *sc, struct mbuild *b, struct fnode *geo, const double *m,
                         struct fnode **mats, int nmats, const char *name, int *srcverts)
{
    size_t nv, npvi;
    const double *V = parr(kid(geo, "Vertices"), &nv);
    const double *PVI = parr(kid(geo, "PolygonVertexIndex"), &npvi);
    if (!V || !PVI)
        return 0;
    nv /= 3;
    if (nv == 0 || nv > (size_t)1 << 30)
        return 0;
    *srcverts += (int)nv;
    struct layer ln, luv, lmat;
    layer_get(geo, "LayerElementNormal", "Normals", "NormalsIndex", "NormalIndex", 3, &ln);
    layer_get(geo, "LayerElementUV", "UV", "UVIndex", NULL, 2, &luv);
    if (!layer_get(geo, "LayerElementMaterial", "Materials", "", NULL, 1, &lmat))
        memset(&lmat, 0, sizeof lmat);
    double nm[9];
    normal_matrix(m, nm);

    int slots = nmats > 0 ? nmats : 1;
    for (int slot = 0; slot < slots; slot++) {
        float color[4];
        char tex[MESH_PATH_MAX];
        unsigned char *texdata;
        size_t texlen;
        material_look(sc, slot < nmats ? mats[slot] : NULL, color, tex, sizeof tex, &texdata,
                      &texlen);
        char pname[64];
        if (slot < nmats) {
            char mn[48];
            object_name(mats[slot], 1, mn, sizeof mn);
            snprintf(pname, sizeof pname, "%s", mn);
        } else {
            snprintf(pname, sizeof pname, "%s", name);
        }
        if (mb_part(b, pname, color, tex[0] ? tex : NULL) < 0) {
            free(texdata);
            return -1;
        }
        b->parts[b->nparts - 1].texdata = texdata;
        b->parts[b->nparts - 1].texlen = texlen;

        size_t start = 0, poly = 0;
        for (size_t k = 0; k < npvi; k++) {
            if (PVI[k] >= 0)
                continue;
            /* polygon poly is corners start..k */
            int pm = 0;
            if (lmat.data) {
                size_t j = lmat.map == 3 ? 0 : poly;
                pm = j < lmat.n ? (int)d_index(lmat.data[j], slots) : 0;
            }
            if (pm == slot || (slot == 0 && (pm < 0 || pm >= slots))) {
                for (size_t c = start + 1; c + 1 <= k; c++) {
                    size_t cs[3] = { start, c, c + 1 };
                    for (int q = 0; q < 3; q++) {
                        size_t ck = cs[q];
                        double raw = PVI[ck];   /* the last corner is -(i + 1) */
                        long long vi = d_index(raw < 0 ? -raw - 1 : raw, (long long)nv);
                        if (vi < 0)
                            vi = 0;
                        float p[3], n[3], uv[2];
                        xform_point(m, V + vi * 3, p);
                        const double *dn = layer_at(&ln, ck, vi, poly);
                        if (dn)
                            xform_normal(nm, dn, n);
                        const double *du = layer_at(&luv, ck, vi, poly);
                        if (du) {
                            uv[0] = (float)du[0];
                            uv[1] = 1 - (float)du[1];   /* bottom-up, as OBJ */
                        }
                        if (mb_vert(b, p, dn ? n : NULL, du ? uv : NULL) < 0)
                            return -1;
                    }
                }
            }
            start = k + 1;
            poly++;
        }
    }
    return 0;
}

struct mesh *mesh_load_fbx(const unsigned char *d, size_t len, const char *path,
                           char *err, size_t errsz)
{
    struct fnode root;
    memset(&root, 0, sizeof root);
    root.name = dupn("", 0);
    if (!root.name) {
        snprintf(err, errsz, "out of memory");
        return NULL;
    }
    int rc;
    if (len >= 18 && memcmp(d, "Kaydara FBX Binary", 18) == 0) {
        rc = parse_binary(d, len, &root);
    } else {
        struct ard r = { (const char *)d, len, 0 };
        rc = a_nodes(&r, &root, 0);
    }
    if (rc < 0) {
        node_free(&root);
        snprintf(err, errsz, "the FBX file is damaged");
        return NULL;
    }

    struct scene sc;
    memset(&sc, 0, sizeof sc);
    sc.objects = kid(&root, "Objects");
    mesh_dirname(path, sc.dir, sizeof sc.dir);
    struct fnode *cs = kid(&root, "Connections");
    if (cs) {
        sc.conns = calloc(cs->nkids ? cs->nkids : 1, sizeof *sc.conns);
        for (int i = 0; sc.conns && i < cs->nkids; i++) {
            struct fnode *c = &cs->kids[i];
            if (strcmp(c->name, "C") != 0 || c->nprops < 3)
                continue;
            struct conn *o = &sc.conns[sc.nconns++];
            o->child = pid(c, 1);
            o->parent = pid(c, 2);
            o->prop[0] = 0;
            if (strcmp(pstr(c, 0), "OP") == 0)
                snprintf(o->prop, sizeof o->prop, "%s", c->nprops > 3 ? pstr(c, 3) : "?");
        }
    }

    /* Z up (3ds Max and others): turn to Y up */
    double up[16];
    m_ident(up);
    double ua[1];
    if (objprop(kid(&root, "GlobalSettings"), "UpAxis", ua, 1) == 1 && ua[0] == 2) {
        double s[1] = { 1 };
        objprop(kid(&root, "GlobalSettings"), "UpAxisSign", s, 1);
        double k = s[0] < 0 ? -1 : 1;
        memset(up, 0, sizeof up);
        up[0] = 1;                      /* x stays; y' = z; z' = -y */
        up[6] = -k;
        up[9] = k;
        up[15] = 1;
    }

    struct mbuild b;
    mb_init(&b);
    int srcverts = 0, failed = 0, geos = 0;
    for (int i = 0; sc.objects && i < sc.objects->nkids && !failed; i++) {
        struct fnode *geo = &sc.objects->kids[i];
        if (!kid(geo, "Vertices") || !kid(geo, "PolygonVertexIndex"))
            continue;
        geos++;
        int64_t gid = pid(geo, 0);
        int placed = 0;
        for (int c = 0; gid && c < sc.nconns && !failed; c++) {
            if (sc.conns[c].child != gid)
                continue;
            struct fnode *mdl = object_by_id(&sc, sc.conns[c].parent, "Model");
            if (!mdl)
                continue;
            double m[16], g[16], w[16];
            model_world(&sc, mdl, m, 0);
            /* the geometric transform: this model's own, not passed on */
            double gt[3] = { 0, 0, 0 }, gr[3] = { 0, 0, 0 }, gz[3] = { 0, 0, 0 },
                   gs[3] = { 1, 1, 1 };
            objprop(mdl, "GeometricTranslation", gt, 3);
            objprop(mdl, "GeometricRotation", gr, 3);
            objprop(mdl, "GeometricScaling", gs, 3);
            m_trs(gt, gr, gz, gs, g);
            m_mul(m, g, w);
            m_mul(up, w, w);
            struct fnode *mats[64];
            int nmats = 0;
            int64_t mid = pid(mdl, 0);
            for (int k = 0; k < sc.nconns && nmats < 64; k++) {
                if (sc.conns[k].parent != mid)
                    continue;
                struct fnode *mt = object_by_id(&sc, sc.conns[k].child, "Material");
                if (mt)
                    mats[nmats++] = mt;
            }
            char name[48];
            object_name(mdl, 1, name, sizeof name);
            failed = emit_geometry(&sc, &b, geo, w, mats, nmats, name, &srcverts) < 0;
            placed = 1;
        }
        if (!placed && !failed) {
            /* FBX 6 (the mesh is the model) or a geometry with no model */
            double m[16];
            if (strcmp(geo->name, "Model") == 0)
                model_local(geo, m);
            else
                m_ident(m);
            m_mul(up, m, m);
            char name[48];
            object_name(geo, geo->nprops > 1 && pid(geo, 0) ? 1 : 0, name, sizeof name);
            failed = emit_geometry(&sc, &b, geo, m, NULL, 0, name, &srcverts) < 0;
        }
    }
    free(sc.conns);
    node_free(&root);
    if (failed) {
        mb_free(&b);
        snprintf(err, errsz, "out of memory");
        return NULL;
    }
    if (geos == 0) {
        mb_free(&b);
        snprintf(err, errsz, "the FBX file has no meshes");
        return NULL;
    }
    struct mesh *m = mb_finish(&b, "FBX", err, errsz);
    if (m)
        m->src_vertices = srcverts;
    return m;
}
