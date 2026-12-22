/*
 * mesh.c - what every loader shares (the triangle-soup builder, normals,
 * bounds, finding files), and the MD2 and OBJ loaders. FBX is in fbx.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include "mesh.h"

/* ---- helpers ---- */

unsigned char *mesh_read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    size_t cap = 1 << 16, n = 0;
    unsigned char *d = malloc(cap + 1);
    while (d) {
        size_t got = fread(d + n, 1, cap - n, f);
        n += got;
        if (n < cap) {
            if (ferror(f)) { free(d); d = NULL; }
            break;
        }
        cap *= 2;
        unsigned char *nd = realloc(d, cap + 1);
        if (!nd) { free(d); d = NULL; break; }
        d = nd;
    }
    fclose(f);
    if (d) {
        d[n] = 0;                   /* text loaders may treat it as a string */
        *len = n;
    }
    return d;
}

void mesh_dirname(const char *path, char *out, size_t sz)
{
    const char *s = strrchr(path, '/');
    size_t n = s ? (size_t)(s - path) : 0;
    if (!s) {
        snprintf(out, sz, ".");
        return;
    }
    if (n == 0)
        n = 1;                      /* "/file" */
    if (n >= sz)
        n = sz - 1;
    memcpy(out, path, n);
    out[n] = 0;
}

static int file_exists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* Case-insensitive search of dir for a file named base, for files made on
   Windows whose names differ in case from what the model says. */
#include <dirent.h>
static int find_nocase(const char *dir, const char *base, char *out, size_t sz)
{
    DIR *dp = opendir(dir);
    if (!dp)
        return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(dp))) {
        if (strcasecmp(de->d_name, base) == 0) {
            snprintf(out, sz, "%s/%s", dir, de->d_name);
            found = 1;
            break;
        }
    }
    closedir(dp);
    return found;
}

int mesh_find_file(const char *dir, const char *name, char *out, size_t sz)
{
    char n[MESH_PATH_MAX];
    snprintf(n, sizeof n, "%s", name);
    for (char *p = n; *p; p++)
        if (*p == '\\')
            *p = '/';
    /* trim spaces and quotes */
    char *s = n;
    while (*s == ' ' || *s == '"' || *s == '\t')
        s++;
    size_t l = strlen(s);
    while (l && (s[l - 1] == ' ' || s[l - 1] == '"' || s[l - 1] == '\r' || s[l - 1] == '\n' ||
                 s[l - 1] == '\t'))
        s[--l] = 0;
    if (!*s)
        return 0;
    if (s[0] == '/' && file_exists(s)) {
        snprintf(out, sz, "%s", s);
        return 1;
    }
    char t[MESH_PATH_MAX * 2];
    if (s[0] != '/') {
        snprintf(t, sizeof t, "%s/%s", dir, s);
        if (file_exists(t)) {
            snprintf(out, sz, "%s", t);
            return 1;
        }
    }
    const char *base = strrchr(s, '/');
    base = base ? base + 1 : s;
    /* "C:/textures/x.png" -> "x.png" too: drop a drive letter */
    if (base[0] && base[1] == ':')
        base += 2;
    snprintf(t, sizeof t, "%s/%s", dir, base);
    if (file_exists(t)) {
        snprintf(out, sz, "%s", t);
        return 1;
    }
    if (find_nocase(dir, base, out, sz))
        return 1;
    /* textures/ and the like beside the model */
    static const char *subs[] = { "textures", "Textures", "texture", "tex", "skins", NULL };
    for (int i = 0; subs[i]; i++) {
        snprintf(t, sizeof t, "%s/%s", dir, subs[i]);
        if (find_nocase(t, base, out, sz))
            return 1;
    }
    return 0;
}

/* ---- the builder ---- */

void mb_init(struct mbuild *b)
{
    memset(b, 0, sizeof *b);
}

void mb_free(struct mbuild *b)
{
    free(b->pos);
    free(b->nrm);
    free(b->uv);
    for (int i = 0; i < b->nparts; i++)
        free(b->parts[i].texdata);
    free(b->parts);
    memset(b, 0, sizeof *b);
}

int mb_part(struct mbuild *b, const char *name, const float color[4], const char *texfile)
{
    struct mesh_part *p;
    if (b->nparts > 0 && b->parts[b->nparts - 1].first == b->n) {
        p = &b->parts[b->nparts - 1];          /* the last one is empty: reuse it */
        free(p->texdata);
    } else {
        p = realloc(b->parts, (b->nparts + 1) * sizeof *p);
        if (!p)
            return -1;
        b->parts = p;
        p = &b->parts[b->nparts++];
    }
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name ? name : "");
    p->first = b->n;
    if (color)
        memcpy(p->color, color, sizeof p->color);
    else
        p->color[0] = p->color[1] = p->color[2] = 0.8f, p->color[3] = 1;
    if (texfile)
        snprintf(p->texfile, sizeof p->texfile, "%s", texfile);
    return 0;
}

int mb_vert(struct mbuild *b, const float p[3], const float *n, const float *uv)
{
    if (b->nparts == 0 && mb_part(b, "default", NULL, NULL) < 0)
        return -1;
    if (b->n == b->cap) {
        int cap = b->cap ? b->cap * 2 : 3072;
        if (cap > (1 << 26))
            return -1;                          /* 64 M vertices: enough */
        float *np = realloc(b->pos, (size_t)cap * 3 * sizeof(float));
        if (np) b->pos = np;
        float *nn = realloc(b->nrm, (size_t)cap * 3 * sizeof(float));
        if (nn) b->nrm = nn;
        float *nu = realloc(b->uv, (size_t)cap * 2 * sizeof(float));
        if (nu) b->uv = nu;
        if (!np || !nn || !nu)
            return -1;
        b->cap = cap;
    }
    float *dp = b->pos + (size_t)b->n * 3, *dn = b->nrm + (size_t)b->n * 3,
          *du = b->uv + (size_t)b->n * 2;
    dp[0] = p[0]; dp[1] = p[1]; dp[2] = p[2];
    if (n) { dn[0] = n[0]; dn[1] = n[1]; dn[2] = n[2]; }
    else dn[0] = dn[1] = dn[2] = 0;
    if (uv) { du[0] = uv[0]; du[1] = uv[1]; b->any_uv = 1; }
    else du[0] = du[1] = 0;
    b->n++;
    return 0;
}

/* Over every frame, leaving out vertices that are not finite (NaN or
   infinity in a damaged file), so one of them cannot make the whole
   model unplaceable. No finite vertex: all zero. */
void mesh_bounds(struct mesh *m)
{
    size_t total = (size_t)m->nframes * m->nverts;
    int any = 0;
    memset(m->bmin, 0, sizeof m->bmin);
    memset(m->bmax, 0, sizeof m->bmax);
    for (size_t i = 0; i < total; i++) {
        const float *v = m->pos + i * 3;
        if (!isfinite(v[0]) || !isfinite(v[1]) || !isfinite(v[2]))
            continue;
        for (int k = 0; k < 3; k++) {
            if (!any || v[k] < m->bmin[k]) m->bmin[k] = v[k];
            if (!any || v[k] > m->bmax[k]) m->bmax[k] = v[k];
        }
        any = 1;
    }
}

struct mesh *mb_finish(struct mbuild *b, const char *format, char *err, size_t errsz)
{
    b->n -= b->n % 3;
    if (b->n == 0) {
        snprintf(err, errsz, "the file has no triangles");
        mb_free(b);
        return NULL;
    }
    struct mesh *m = calloc(1, sizeof *m);
    if (!m) {
        snprintf(err, errsz, "out of memory");
        mb_free(b);
        return NULL;
    }
    snprintf(m->format, sizeof m->format, "%s", format);
    m->nverts = b->n;
    m->nframes = 1;
    m->pos = b->pos;
    m->nrm = b->nrm;
    m->uv = b->any_uv ? b->uv : (free(b->uv), NULL);
    /* the parts, without empty ones */
    int np = 0;
    for (int i = 0; i < b->nparts; i++) {
        int end = i + 1 < b->nparts ? b->parts[i + 1].first : b->n;
        b->parts[i].count = end - b->parts[i].first;
        if (b->parts[i].count > 0)
            b->parts[np++] = b->parts[i];
        else
            free(b->parts[i].texdata);
    }
    m->parts = b->parts;
    m->nparts = np;
    memset(b, 0, sizeof *b);

    int have = 0;
    for (int i = 0; i < m->nverts * 3 && !have; i++)
        have = m->nrm[i] != 0;
    m->file_normals = have;
    mesh_make_normals(m->pos, m->nrm, m->nverts, 1);
    mesh_bounds(m);
    return m;
}

void mesh_free(struct mesh *m)
{
    if (!m)
        return;
    free(m->pos);
    free(m->nrm);
    free(m->uv);
    for (int i = 0; i < m->nparts; i++)
        free(m->parts[i].texdata);
    free(m->parts);
    free(m->anims);
    free(m->frame_names);
    free(m);
}

/* ---- normals ---- */

static uint32_t hash_pos(const float *p)
{
    uint32_t h = 2166136261u;
    for (int k = 0; k < 3; k++) {
        float f = p[k] + 0.0f;                  /* -0 becomes +0 */
        uint32_t u;
        memcpy(&u, &f, 4);
        h = (h ^ u) * 16777619u;
        h ^= h >> 15;
    }
    return h;
}

void mesh_make_normals(float *pos, float *nrm, int nverts, int only_missing)
{
    int ntri = nverts / 3;
    if (only_missing) {
        int missing = 0;
        for (int v = 0; v < nverts && !missing; v++)
            missing = nrm[v * 3] == 0 && nrm[v * 3 + 1] == 0 && nrm[v * 3 + 2] == 0;
        if (!missing)
            return;
    }
    float *fn = malloc((size_t)ntri * 4 * sizeof(float));    /* unit normal, weight */
    size_t hcap = 16;
    while (hcap < (size_t)nverts * 2)
        hcap *= 2;
    int *table = malloc(hcap * sizeof(int));                /* a group's first vertex */
    int *next = malloc((size_t)nverts * sizeof(int));       /* next vertex in the group */
    int *first = malloc((size_t)nverts * sizeof(int));      /* each vertex's group head */
    if (!fn || !table || !next || !first)
        goto out;

    for (int t = 0; t < ntri; t++) {
        const float *a = pos + t * 9, *b = a + 3, *c = a + 6;
        float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                       e1[0] * e2[1] - e1[1] * e2[0] };
        float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        float *o = fn + t * 4;
        if (l > 0) { o[0] = n[0] / l; o[1] = n[1] / l; o[2] = n[2] / l; }
        else o[0] = o[1] = o[2] = 0;
        o[3] = l;
    }

    for (size_t i = 0; i < hcap; i++)
        table[i] = -1;
    for (int v = 0; v < nverts; v++) {
        const float *p = pos + v * 3;
        size_t h = hash_pos(p) & (hcap - 1);
        for (;;) {
            int g = table[h];
            if (g < 0) {
                table[h] = v;
                first[v] = v;
                next[v] = -1;
                break;
            }
            const float *q = pos + g * 3;
            if (q[0] == p[0] && q[1] == p[1] && q[2] == p[2]) {
                first[v] = g;
                next[v] = next[g];              /* after the head */
                next[g] = v;
                break;
            }
            h = (h + 1) & (hcap - 1);
        }
    }

    for (int v = 0; v < nverts; v++) {
        float *n = nrm + v * 3;
        if (only_missing && (n[0] != 0 || n[1] != 0 || n[2] != 0))
            continue;
        const float *own = fn + (v / 3) * 4;
        float s[3] = { 0, 0, 0 };
        int seen = 0;
        for (int d = first[v]; d >= 0 && seen < 512; d = next[d], seen++) {
            const float *o = fn + (d / 3) * 4;
            float dot = own[0] * o[0] + own[1] * o[1] + own[2] * o[2];
            if (dot > 0.5f || (own[0] == 0 && own[1] == 0 && own[2] == 0)) {
                s[0] += o[0] * o[3];
                s[1] += o[1] * o[3];
                s[2] += o[2] * o[3];
            }
        }
        float l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        if (l > 0) { n[0] = s[0] / l; n[1] = s[1] / l; n[2] = s[2] / l; }
        else if (own[0] || own[1] || own[2]) { n[0] = own[0]; n[1] = own[1]; n[2] = own[2]; }
        else { n[0] = 0; n[1] = 1; n[2] = 0; }
    }
out:
    free(fn);
    free(table);
    free(next);
    free(first);
}

/* ---- textures beside a model ---- */

static const char *tex_exts[] = { ".png", ".tga", ".jpg", ".jpeg", ".bmp", ".pcx", ".webp",
                                  ".gif", NULL };

/* stem: a file name without its extension (any directories dropped) */
static int find_texture_stem(const char *dir, const char *stem, char *out, size_t sz)
{
    char name[MESH_PATH_MAX];
    for (int i = 0; tex_exts[i]; i++) {
        snprintf(name, sizeof name, "%s%s", stem, tex_exts[i]);
        if (mesh_find_file(dir, name, out, sz))
            return 1;
    }
    return 0;
}

static void stem_of(const char *path, char *out, size_t sz)
{
    const char *s = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            s = p + 1;
    snprintf(out, sz, "%s", s);
    char *dot = strrchr(out, '.');
    if (dot && dot != out)
        *dot = 0;
}

/* ---- MD2 (Quake II) ---- */

static int32_t rd32(const unsigned char *p)
{
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
                     (uint32_t)p[3] << 24);
}

static float rdf(const unsigned char *p)
{
    uint32_t u = (uint32_t)rd32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static int16_t rd16(const unsigned char *p)
{
    return (int16_t)(p[0] | p[1] << 8);
}

static int in_file(size_t len, int32_t ofs, int64_t count, int64_t size)
{
    return ofs >= 0 && count >= 0 && (int64_t)ofs + count * size <= (int64_t)len;
}

struct mesh *mesh_load_md2(const unsigned char *d, size_t len, const char *path,
                           char *err, size_t errsz)
{
    if (len < 68 || memcmp(d, "IDP2", 4) != 0) {
        snprintf(err, errsz, "not an MD2 file");
        return NULL;
    }
    int32_t version = rd32(d + 4), skinw = rd32(d + 8), skinh = rd32(d + 12),
            framesize = rd32(d + 16), nskins = rd32(d + 20), nxyz = rd32(d + 24),
            nst = rd32(d + 28), ntris = rd32(d + 32), nframes = rd32(d + 40),
            ofs_skins = rd32(d + 44), ofs_st = rd32(d + 48), ofs_tris = rd32(d + 52),
            ofs_frames = rd32(d + 56);
    if (version != 8) {
        snprintf(err, errsz, "MD2 version %d (only 8 is known)", (int)version);
        return NULL;
    }
    if (nxyz <= 0 || ntris <= 0 || nframes <= 0 || nxyz > 65536 || ntris > 1 << 20 ||
        nframes > 4096 || framesize < 40 + nxyz * 4 || nst < 0 || nskins < 0 ||
        !in_file(len, ofs_tris, ntris, 12) || !in_file(len, ofs_st, nst, 4) ||
        !in_file(len, ofs_frames, nframes, framesize) || !in_file(len, ofs_skins, nskins, 64)) {
        snprintf(err, errsz, "the MD2 file is damaged");
        return NULL;
    }

    struct mesh *m = calloc(1, sizeof *m);
    int nv = ntris * 3;
    if (m) {
        m->pos = malloc((size_t)nframes * nv * 3 * sizeof(float));
        m->nrm = malloc((size_t)nframes * nv * 3 * sizeof(float));
        m->uv = nst > 0 ? malloc((size_t)nv * 2 * sizeof(float)) : NULL;
        m->frame_names = calloc(nframes, 16);
        m->parts = calloc(1, sizeof *m->parts);
    }
    if (!m || !m->pos || !m->nrm || (nst > 0 && !m->uv) || !m->frame_names || !m->parts) {
        mesh_free(m);
        snprintf(err, errsz, "out of memory");
        return NULL;
    }
    snprintf(m->format, sizeof m->format, "MD2");
    m->nverts = nv;
    m->nframes = nframes;
    m->src_vertices = nxyz;

    /* texture coordinates (the same in every frame) */
    const unsigned char *tris = d + ofs_tris;
    if (m->uv) {
        float sw = skinw > 0 ? (float)skinw : 1, sh = skinh > 0 ? (float)skinh : 1;
        for (int t = 0; t < ntris; t++)
            for (int k = 0; k < 3; k++) {
                int si = (uint16_t)rd16(tris + t * 12 + 6 + k * 2);
                if (si >= nst) si = 0;
                const unsigned char *st = d + ofs_st + si * 4;
                /* MD2 skins have t = 0 at the top: as the image's first row */
                m->uv[(t * 3 + k) * 2] = (rd16(st) + 0.5f) / sw;
                m->uv[(t * 3 + k) * 2 + 1] = (rd16(st + 2) + 0.5f) / sh;
            }
    }

    for (int f = 0; f < nframes; f++) {
        const unsigned char *fr = d + ofs_frames + (size_t)f * framesize;
        float sc[3] = { rdf(fr), rdf(fr + 4), rdf(fr + 8) };
        float tr[3] = { rdf(fr + 12), rdf(fr + 16), rdf(fr + 20) };
        memcpy(m->frame_names[f], fr + 24, 15);
        const unsigned char *verts = fr + 40;
        float *out = m->pos + (size_t)f * nv * 3;
        for (int t = 0; t < ntris; t++)
            for (int k = 0; k < 3; k++) {
                int vi = (uint16_t)rd16(tris + t * 12 + k * 2);
                if (vi >= nxyz) vi = 0;
                const unsigned char *v = verts + vi * 4;
                float q[3];                     /* Quake: x forward, y left, z up */
                for (int a = 0; a < 3; a++)
                    q[a] = v[a] * sc[a] + tr[a];
                float *o = out + (t * 3 + k) * 3;
                o[0] = q[1];                    /* GL: x right, y up, z towards us */
                o[1] = q[2];
                o[2] = q[0];
            }
        /* MD2's normals are an index into Quake's table of 162; work them
           out from the faces instead, as smooth as the model is */
        float *n = m->nrm + (size_t)f * nv * 3;
        memset(n, 0, (size_t)nv * 3 * sizeof(float));
        mesh_make_normals(out, n, nv, 0);
    }
    /* MD2 counts triangles clockwise; GL's front faces are anticlockwise */
    for (int f = 0; f < nframes; f++) {
        float *p = m->pos + (size_t)f * nv * 3, *n = m->nrm + (size_t)f * nv * 3;
        for (int t = 0; t < ntris; t++) {
            float tmp[3];
            memcpy(tmp, p + (t * 3 + 1) * 3, sizeof tmp);
            memcpy(p + (t * 3 + 1) * 3, p + (t * 3 + 2) * 3, sizeof tmp);
            memcpy(p + (t * 3 + 2) * 3, tmp, sizeof tmp);
            memcpy(tmp, n + (t * 3 + 1) * 3, sizeof tmp);
            memcpy(n + (t * 3 + 1) * 3, n + (t * 3 + 2) * 3, sizeof tmp);
            memcpy(n + (t * 3 + 2) * 3, tmp, sizeof tmp);
            for (int a = 0; a < 3; a++)         /* the normals were made from the old order */
                n[t * 9 + a] = -n[t * 9 + a], n[t * 9 + 3 + a] = -n[t * 9 + 3 + a],
                n[t * 9 + 6 + a] = -n[t * 9 + 6 + a];
        }
    }
    if (m->uv)
        for (int t = 0; t < ntris; t++) {
            float *u = m->uv + t * 6, a = u[2], b = u[3];
            u[2] = u[4]; u[3] = u[5]; u[4] = a; u[5] = b;
        }

    /* animations: runs of frames with the same name but for the digits */
    m->anims = calloc(nframes, sizeof *m->anims);
    if (m->anims) {
        for (int f = 0; f < nframes; f++) {
            char base[32];
            snprintf(base, sizeof base, "%s", m->frame_names[f]);
            size_t l = strlen(base);
            while (l > 0 && isdigit((unsigned char)base[l - 1]))
                base[--l] = 0;
            if (l > 1 && base[l - 1] == '_')
                base[--l] = 0;
            if (l == 0)
                snprintf(base, sizeof base, "frames");
            if (m->nanims > 0 && strcmp(m->anims[m->nanims - 1].name, base) == 0) {
                m->anims[m->nanims - 1].last = f;
            } else {
                struct mesh_anim *a = &m->anims[m->nanims++];
                snprintf(a->name, sizeof a->name, "%s", base);
                a->first = a->last = f;
            }
        }
    }

    /* the skin: as the file names it, or beside the model */
    struct mesh_part *p = &m->parts[0];
    m->nparts = 1;
    snprintf(p->name, sizeof p->name, "skin");
    p->first = 0;
    p->count = nv;
    p->color[0] = p->color[1] = p->color[2] = p->color[3] = 1;
    char dir[MESH_PATH_MAX], stem[MESH_PATH_MAX];
    mesh_dirname(path, dir, sizeof dir);
    if (nskins > 0) {
        char sk[65];
        memcpy(sk, d + ofs_skins, 64);
        sk[64] = 0;
        snprintf(m->skin, sizeof m->skin, "%s", sk);
    }
    int found = 0;
    for (int s = 0; s < nskins && !found; s++) {
        char sk[65];
        memcpy(sk, d + ofs_skins + s * 64, 64);
        sk[64] = 0;
        found = mesh_find_file(dir, sk, p->texfile, sizeof p->texfile);
        if (!found) {
            stem_of(sk, stem, sizeof stem);
            found = find_texture_stem(dir, stem, p->texfile, sizeof p->texfile);
        }
    }
    if (!found) {
        stem_of(path, stem, sizeof stem);
        found = find_texture_stem(dir, stem, p->texfile, sizeof p->texfile);
    }
    if (!found)
        found = find_texture_stem(dir, "skin", p->texfile, sizeof p->texfile);
    m->file_normals = 0;
    mesh_bounds(m);
    return m;
}

/* ---- OBJ (Wavefront) ---- */

struct farr { float *v; int n, cap, w; };

static int farr_push(struct farr *a, const float *x)
{
    if (a->n == a->cap) {
        int cap = a->cap ? a->cap * 2 : 1024;
        float *nv = realloc(a->v, (size_t)cap * a->w * sizeof(float));
        if (!nv)
            return -1;
        a->v = nv;
        a->cap = cap;
    }
    memcpy(a->v + (size_t)a->n * a->w, x, a->w * sizeof(float));
    a->n++;
    return 0;
}

struct objmat {
    char name[64];
    float color[4];
    char tex[MESH_PATH_MAX];
};

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    return s;
}

/* The rest of a line, without trailing blanks, into out. */
static void rest_of_line(const char *s, char *out, size_t sz)
{
    s = skip_ws(s);
    size_t n = 0;
    while (s[n] && s[n] != '\n' && s[n] != '\r')
        n++;
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        n--;
    if (n >= sz)
        n = sz - 1;
    memcpy(out, s, n);
    out[n] = 0;
}

/* A texture statement's file: the whole rest if that is a file, else its
   last word (after options such as -s 1 1 1). */
static int tex_statement(const char *dir, const char *s, char *out, size_t sz)
{
    char line[MESH_PATH_MAX];
    rest_of_line(s, line, sizeof line);
    if (line[0] != '-' && mesh_find_file(dir, line, out, sz))
        return 1;
    char *last = strrchr(line, ' ');
    char *tab = strrchr(line, '\t');
    if (tab > last)
        last = tab;
    return mesh_find_file(dir, last ? last + 1 : line, out, sz);
}

/* Up to n numbers from s, on this line only, into out (the rest are left
   as they were); how many were read. As sscanf("%f %f %f") but in time
   for the line alone: sscanf measures the whole rest of the text first,
   which makes a big file quadratic. */
static int read_floats(const char *s, float *out, int n)
{
    int k = 0;
    while (k < n) {
        s = skip_ws(s);
        if (*s == '\n' || *s == '\r' || !*s)
            break;
        char *e;
        float f = strtof(s, &e);
        if (e == s)
            break;
        out[k++] = f;
        s = e;
    }
    return k;
}

static int keyword(const char *s, const char *kw)
{
    size_t l = strlen(kw);
    return strncmp(s, kw, l) == 0 && (s[l] == ' ' || s[l] == '\t');
}

static void load_mtl(const char *dir, const char *file, struct objmat **mats, int *nmats)
{
    char path[MESH_PATH_MAX];
    if (!mesh_find_file(dir, file, path, sizeof path))
        return;
    size_t len;
    char *text = (char *)mesh_read_file(path, &len);
    if (!text)
        return;
    char mdir[MESH_PATH_MAX];               /* its textures are relative to it */
    mesh_dirname(path, mdir, sizeof mdir);
    struct objmat *cur = NULL;
    for (char *line = text; line && *line;) {
        char *nl = strchr(line, '\n');
        const char *s = skip_ws(line);
        if (keyword(s, "newmtl")) {
            struct objmat *nm = realloc(*mats, (*nmats + 1) * sizeof *nm);
            if (nm) {
                *mats = nm;
                cur = &nm[(*nmats)++];
                memset(cur, 0, sizeof *cur);
                rest_of_line(s + 6, cur->name, sizeof cur->name);
                cur->color[0] = cur->color[1] = cur->color[2] = 0.8f;
                cur->color[3] = 1;
            }
        } else if (cur && keyword(s, "Kd")) {
            read_floats(s + 2, cur->color, 3);
        } else if (cur && keyword(s, "d")) {
            read_floats(s + 1, &cur->color[3], 1);
        } else if (cur && keyword(s, "Tr")) {
            float tr = 0;
            if (read_floats(s + 2, &tr, 1) == 1)
                cur->color[3] = 1 - tr;
        } else if (cur && keyword(s, "map_Kd")) {
            if (!tex_statement(mdir, s + 6, cur->tex, sizeof cur->tex))
                tex_statement(dir, s + 6, cur->tex, sizeof cur->tex);
        }
        line = nl ? nl + 1 : NULL;
    }
    free(text);
}

/* "v/vt/vn" with any of them left out; 1-based, negative from the end. */
static const char *face_corner(const char *s, long idx[3])
{
    idx[0] = idx[1] = idx[2] = 0;
    char *e;
    idx[0] = strtol(s, &e, 10);
    if (e == s)
        return NULL;
    s = e;
    if (*s == '/') {
        s++;
        if (*s != '/') {
            idx[1] = strtol(s, &e, 10);
            s = e;
        }
        if (*s == '/') {
            s++;
            idx[2] = strtol(s, &e, 10);
            s = e;
        }
    }
    while (*s && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r')
        s++;
    return s;
}

static long fix_index(long i, int n)
{
    if (i > 0)
        return i - 1 < n ? i - 1 : -1;
    if (i < 0)
        return n + i >= 0 ? n + i : -1;
    return -1;
}

struct mesh *mesh_load_obj(const char *text, size_t len, const char *path,
                           char *err, size_t errsz)
{
    (void)len;
    struct farr v = { .w = 3 }, vt = { .w = 2 }, vn = { .w = 3 };
    struct objmat *mats = NULL;
    int nmats = 0;
    struct mbuild b;
    mb_init(&b);
    char dir[MESH_PATH_MAX];
    mesh_dirname(path, dir, sizeof dir);
    long (*poly)[3] = NULL;
    int polycap = 0;
    int oom = 0;

    for (const char *line = text; line && *line && !oom;) {
        const char *nl = strchr(line, '\n');
        const char *s = skip_ws(line);
        if (s[0] == 'v' && (s[1] == ' ' || s[1] == '\t')) {
            float p[3] = { 0, 0, 0 };
            read_floats(s + 2, p, 3);
            oom = farr_push(&v, p) < 0;
        } else if (s[0] == 'v' && s[1] == 't' && (s[2] == ' ' || s[2] == '\t')) {
            float t[2] = { 0, 0 };
            read_floats(s + 3, t, 2);
            t[1] = 1 - t[1];                    /* OBJ's v = 0 is the image's bottom */
            oom = farr_push(&vt, t) < 0;
        } else if (s[0] == 'v' && s[1] == 'n' && (s[2] == ' ' || s[2] == '\t')) {
            float n[3] = { 0, 0, 0 };
            read_floats(s + 3, n, 3);
            oom = farr_push(&vn, n) < 0;
        } else if (s[0] == 'f' && (s[1] == ' ' || s[1] == '\t')) {
            int nc = 0;
            const char *p = s + 2;
            for (;;) {
                p = skip_ws(p);
                if (!*p || *p == '\n' || *p == '\r' || *p == '#')
                    break;
                long idx[3];
                const char *e = face_corner(p, idx);
                if (!e)
                    break;
                p = e;
                if (nc == polycap) {
                    polycap = polycap ? polycap * 2 : 16;
                    long (*np)[3] = realloc(poly, polycap * sizeof *poly);
                    if (!np) { oom = 1; break; }
                    poly = np;
                }
                poly[nc][0] = fix_index(idx[0], v.n);
                poly[nc][1] = idx[1] ? fix_index(idx[1], vt.n) : -1;
                poly[nc][2] = idx[2] ? fix_index(idx[2], vn.n) : -1;
                if (poly[nc][0] >= 0)
                    nc++;
            }
            for (int i = 1; i + 1 < nc && !oom; i++) {
                int c[3] = { 0, i, i + 1 };
                for (int k = 0; k < 3; k++) {
                    long *q = poly[c[k]];
                    oom |= mb_vert(&b, v.v + q[0] * 3, q[2] >= 0 ? vn.v + q[2] * 3 : NULL,
                                   q[1] >= 0 ? vt.v + q[1] * 2 : NULL) < 0;
                }
            }
        } else if (keyword(s, "mtllib")) {
            char name[MESH_PATH_MAX];
            rest_of_line(s + 6, name, sizeof name);
            char found[MESH_PATH_MAX];
            if (mesh_find_file(dir, name, found, sizeof found)) {
                load_mtl(dir, name, &mats, &nmats);
            } else {                            /* several files on one line */
                char *save = NULL;
                for (char *t = strtok_r(name, " \t", &save); t; t = strtok_r(NULL, " \t", &save))
                    load_mtl(dir, t, &mats, &nmats);
            }
        } else if (keyword(s, "usemtl")) {
            char name[64];
            rest_of_line(s + 6, name, sizeof name);
            struct objmat *m = NULL;
            for (int i = 0; i < nmats; i++)
                if (strcmp(mats[i].name, name) == 0)
                    m = &mats[i];
            oom = mb_part(&b, name, m ? m->color : NULL, m && m->tex[0] ? m->tex : NULL) < 0;
        }
        line = nl ? nl + 1 : NULL;
    }
    int nsrc = v.n;
    free(v.v);
    free(vt.v);
    free(vn.v);
    free(poly);
    free(mats);
    if (oom) {
        mb_free(&b);
        snprintf(err, errsz, "out of memory");
        return NULL;
    }
    struct mesh *m = mb_finish(&b, "OBJ", err, errsz);
    if (m)
        m->src_vertices = nsrc;
    return m;
}

/* ---- any of them ---- */

static int ends_with(const char *s, const char *ext)
{
    size_t l = strlen(s), e = strlen(ext);
    return l >= e && strcasecmp(s + l - e, ext) == 0;
}

struct mesh *mesh_load(const char *path, char *err, size_t errsz)
{
    size_t len = 0;
    unsigned char *d = mesh_read_file(path, &len);
    if (!d) {
        snprintf(err, errsz, "cannot read %s", path);
        return NULL;
    }
    struct mesh *m;
    if (len >= 4 && memcmp(d, "IDP2", 4) == 0)
        m = mesh_load_md2(d, len, path, err, errsz);
    else if ((len >= 18 && memcmp(d, "Kaydara FBX Binary", 18) == 0) || ends_with(path, ".fbx"))
        m = mesh_load_fbx(d, len, path, err, errsz);
    else if (ends_with(path, ".md2"))
        m = mesh_load_md2(d, len, path, err, errsz);
    else
        m = mesh_load_obj((const char *)d, len, path, err, errsz);
    free(d);
    return m;
}
