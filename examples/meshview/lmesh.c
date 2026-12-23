/*
 * lmesh.c - the Lua module "mesh": load an MD2, OBJ or FBX file and draw
 * it with OpenGL 1.1 vertex arrays, its frames blended for smooth
 * animation, each part with its colour and texture.
 *
 *   local mesh = require "mesh"
 *   local m = assert(mesh.load("/home/me/ship.obj"))   -- needs a GL context
 *   m:draw(1, 2, 0.25, { textured = true })            -- 1/4 of the way to frame 2
 *
 * The textures are made when the mesh is loaded, in the GL context that
 * is current then (parent:glview() makes one): PNG, JPEG, TGA, BMP, GIF, WebP
 * (libimage) and PCX (here, for MD2 skins).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/lept.h>
#include <image.h>
#include "lua.h"
#include "lauxlib.h"
#include "mesh.h"
#include "meshview.h"

#define MESH_MT "meshview.mesh"

struct lmesh {
    struct mesh *m;
    float *tmp_pos, *tmp_nrm;           /* blended frames */
    unsigned char *tex_alpha;           /* per part: its texture has see-through pixels */
    int textures_failed;
    unsigned gen;                       /* meshview_gl_generation of its textures */
    char tex_error[160];
    char path[MESH_PATH_MAX];
};

/* ---- textures ---- */

/* PCX, 8 bits a pixel: 256 colours (a palette at the end) or 3 planes. */
static unsigned char *pcx_decode(const unsigned char *d, size_t len, int *w, int *h)
{
    if (len < 128 + 1 || d[0] != 10 || d[2] != 1 || d[3] != 8)
        return NULL;
    int xmin = d[4] | d[5] << 8, ymin = d[6] | d[7] << 8, xmax = d[8] | d[9] << 8,
        ymax = d[10] | d[11] << 8, planes = d[65], bpl = d[66] | d[67] << 8;
    int W = xmax - xmin + 1, H = ymax - ymin + 1;
    if (W <= 0 || H <= 0 || W > 8192 || H > 8192 || bpl < W || (planes != 1 && planes != 3))
        return NULL;
    const unsigned char *pal = NULL;
    if (planes == 1) {
        if (len < 128 + 769 || d[len - 769] != 12)
            return NULL;
        pal = d + len - 768;
    }
    size_t linelen = (size_t)planes * bpl;
    unsigned char *line = malloc(linelen);
    unsigned char *out = malloc((size_t)W * H * 4);
    if (!line || !out) {
        free(line);
        free(out);
        return NULL;
    }
    size_t pos = 128;
    for (int y = 0; y < H; y++) {
        size_t n = 0;
        while (n < linelen) {
            unsigned char c = pos < len ? d[pos++] : 0;
            int run = 1;
            if ((c & 0xC0) == 0xC0) {
                run = c & 0x3F;
                c = pos < len ? d[pos++] : 0;
            }
            while (run-- > 0 && n < linelen)
                line[n++] = c;
        }
        unsigned char *o = out + (size_t)y * W * 4;
        for (int x = 0; x < W; x++, o += 4) {
            if (planes == 1) {
                const unsigned char *p = pal + line[x] * 3;
                o[0] = p[0]; o[1] = p[1]; o[2] = p[2];
            } else {
                o[0] = line[x]; o[1] = line[bpl + x]; o[2] = line[2 * bpl + x];
            }
            o[3] = 255;
        }
    }
    free(line);
    *w = W;
    *h = H;
    return out;
}

/* A GL texture from RGBA pixels, top row first (as the models' texture
   coordinates expect): mipmapped, repeating. */
static GLuint upload_rgba(const unsigned char *px, int w, int h, int *alpha)
{
    *alpha = 0;
    for (size_t i = 3; i < (size_t)w * h * 4 && !*alpha; i += 4)
        *alpha = px[i] < 128;
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    /* GLU scales it to a power of two, as GL 1.1 needs */
    if (gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px) != 0) {
        glBindTexture(GL_TEXTURE_2D, 0);
        glDeleteTextures(1, &id);
        return 0;                       /* no memory, or a size GL cannot take */
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return id;
}

static GLuint texture_from_bytes(const unsigned char *d, size_t len, int *alpha, char *err,
                                 size_t errsz)
{
    int w, h;
    unsigned char *px = pcx_decode(d, len, &w, &h);
    if (px) {
        GLuint id = upload_rgba(px, w, h, alpha);
        free(px);
        if (!id)
            snprintf(err, errsz, "the texture could not be made (%dx%d)", w, h);
        return id;
    }
    int e = 0;
    struct image *im = image_load_memory(d, len, &e);
    if (!im) {
        snprintf(err, errsz, "%s", image_strerror(e));
        return 0;
    }
    GLuint id = upload_rgba(im->pixels, im->width, im->height, alpha);
    if (!id)
        snprintf(err, errsz, "the texture could not be made (%dx%d)", im->width, im->height);
    image_free(im);
    return id;
}

static GLuint texture_from_file(const char *path, int *alpha, char *err, size_t errsz)
{
    size_t len;
    unsigned char *d = mesh_read_file(path, &len);
    if (!d) {
        snprintf(err, errsz, "cannot read %s", path);
        return 0;
    }
    GLuint id = texture_from_bytes(d, len, alpha, err, errsz);
    free(d);
    return id;
}

static void need_context(lua_State *L)
{
    if (!lglGetCurrentContext())
        luaL_error(L, "no GL context: make a glview first");
}

/* Textures made in a context that is gone (the window closed, maybe
   opened again): forget their names, which are not ours any more. */
static void forget_stale(struct lmesh *lm)
{
    if (lm->gen == meshview_gl_generation)
        return;
    for (int i = 0; lm->m && i < lm->m->nparts; i++)
        lm->m->parts[i].gltex = 0;
    lm->gen = meshview_gl_generation;
}

static void drop_textures(struct lmesh *lm)
{
    forget_stale(lm);
    /* with the window closed, its context took the textures with it */
    if (!lglGetCurrentContext()) {
        for (int i = 0; lm->m && i < lm->m->nparts; i++)
            lm->m->parts[i].gltex = 0;
        return;
    }
    for (int i = 0; lm->m && i < lm->m->nparts; i++)
        if (lm->m->parts[i].gltex) {
            GLuint id = lm->m->parts[i].gltex;
            glDeleteTextures(1, &id);
            lm->m->parts[i].gltex = 0;
        }
}

static void load_textures(struct lmesh *lm)
{
    for (int i = 0; i < lm->m->nparts; i++) {
        struct mesh_part *p = &lm->m->parts[i];
        char err[160] = "";
        int alpha = 0;
        if (p->texdata)
            p->gltex = texture_from_bytes(p->texdata, p->texlen, &alpha, err, sizeof err);
        else if (p->texfile[0])
            p->gltex = texture_from_file(p->texfile, &alpha, err, sizeof err);
        else
            continue;
        lm->tex_alpha[i] = (unsigned char)alpha;
        if (!p->gltex) {
            lm->textures_failed++;
            snprintf(lm->tex_error, sizeof lm->tex_error, "%s", err);
        }
    }
}

/* ---- the module ---- */

static struct lmesh *check(lua_State *L)
{
    struct lmesh *lm = luaL_checkudata(L, 1, MESH_MT);
    if (!lm->m)
        luaL_error(L, "the mesh is closed");
    forget_stale(lm);
    return lm;
}

static int l_load(lua_State *L)
{
    const char *path = luaL_checkstring(L, 1);
    need_context(L);
    struct lmesh *lm = lua_newuserdatauv(L, sizeof *lm, 0);
    memset(lm, 0, sizeof *lm);
    luaL_setmetatable(L, MESH_MT);
    lm->gen = meshview_gl_generation;
    char err[256];
    lm->m = mesh_load(path, err, sizeof err);
    if (!lm->m) {
        lua_pushnil(L);
        lua_pushstring(L, err);
        return 2;
    }
    snprintf(lm->path, sizeof lm->path, "%s", path);
    size_t nv = (size_t)lm->m->nverts * 3;
    lm->tmp_pos = malloc(nv * sizeof(float));
    lm->tmp_nrm = malloc(nv * sizeof(float));
    lm->tex_alpha = calloc(lm->m->nparts ? lm->m->nparts : 1, 1);
    if (!lm->tmp_pos || !lm->tmp_nrm || !lm->tex_alpha)
        return luaL_error(L, "out of memory");
    load_textures(lm);
    return 1;
}

static int l_gc(lua_State *L)
{
    struct lmesh *lm = luaL_checkudata(L, 1, MESH_MT);
    if (lm->m) {
        drop_textures(lm);
        mesh_free(lm->m);
        lm->m = NULL;
    }
    free(lm->tmp_pos);
    free(lm->tmp_nrm);
    free(lm->tex_alpha);
    lm->tmp_pos = lm->tmp_nrm = NULL;
    lm->tex_alpha = NULL;
    return 0;
}

static void set_vec(lua_State *L, const char *key, const float *v)
{
    lua_createtable(L, 3, 0);
    for (int k = 0; k < 3; k++) {
        lua_pushnumber(L, v[k]);
        lua_rawseti(L, -2, k + 1);
    }
    lua_setfield(L, -2, key);
}

static int l_info(lua_State *L)
{
    struct lmesh *lm = check(L);
    struct mesh *m = lm->m;
    lua_newtable(L);
    lua_pushstring(L, m->format); lua_setfield(L, -2, "format");
    lua_pushstring(L, lm->path); lua_setfield(L, -2, "path");
    lua_pushinteger(L, m->nverts / 3); lua_setfield(L, -2, "triangles");
    lua_pushinteger(L, m->src_vertices); lua_setfield(L, -2, "vertices");
    lua_pushinteger(L, m->nframes); lua_setfield(L, -2, "frames");
    lua_pushinteger(L, m->nparts); lua_setfield(L, -2, "parts");
    lua_pushinteger(L, m->nanims); lua_setfield(L, -2, "animations");
    lua_pushboolean(L, m->uv != NULL); lua_setfield(L, -2, "texcoords");
    lua_pushboolean(L, m->file_normals); lua_setfield(L, -2, "file_normals");
    int textured = 0;
    for (int i = 0; i < m->nparts; i++)
        textured += m->parts[i].gltex != 0;
    lua_pushinteger(L, textured); lua_setfield(L, -2, "textures");
    lua_pushinteger(L, lm->textures_failed); lua_setfield(L, -2, "textures_failed");
    if (lm->tex_error[0]) {
        lua_pushstring(L, lm->tex_error);
        lua_setfield(L, -2, "texture_error");
    }
    if (m->skin[0]) {
        lua_pushstring(L, m->skin);
        lua_setfield(L, -2, "skin");
    }
    set_vec(L, "min", m->bmin);
    set_vec(L, "max", m->bmax);
    float c[3], r = 0;
    for (int k = 0; k < 3; k++) {
        c[k] = (m->bmin[k] + m->bmax[k]) / 2;
        float e = (m->bmax[k] - m->bmin[k]) / 2;
        r += e * e;
    }
    set_vec(L, "center", c);
    lua_pushnumber(L, sqrtf(r)); lua_setfield(L, -2, "radius");
    return 1;
}

static int l_parts(lua_State *L)
{
    struct lmesh *lm = check(L);
    lua_createtable(L, lm->m->nparts, 0);
    for (int i = 0; i < lm->m->nparts; i++) {
        struct mesh_part *p = &lm->m->parts[i];
        lua_createtable(L, 0, 6);
        lua_pushstring(L, p->name); lua_setfield(L, -2, "name");
        lua_pushinteger(L, p->count / 3); lua_setfield(L, -2, "triangles");
        unsigned rgb = 0;
        for (int k = 0; k < 3; k++) {
            float c = !(p->color[k] > 0) ? 0 : p->color[k] > 1 ? 1 : p->color[k];   /* NaN: 0 */
            rgb = rgb << 8 | (unsigned)(c * 255 + 0.5f);
        }
        lua_pushinteger(L, rgb); lua_setfield(L, -2, "color");
        lua_pushnumber(L, p->color[3]); lua_setfield(L, -2, "alpha");
        if (p->texfile[0]) {
            lua_pushstring(L, p->texfile);
            lua_setfield(L, -2, "texture");
        } else if (p->texdata) {
            lua_pushstring(L, "(embedded)");
            lua_setfield(L, -2, "texture");
        }
        lua_pushboolean(L, p->gltex != 0); lua_setfield(L, -2, "textured");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int l_anims(lua_State *L)
{
    struct lmesh *lm = check(L);
    lua_createtable(L, lm->m->nanims, 0);
    for (int i = 0; i < lm->m->nanims; i++) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, lm->m->anims[i].name); lua_setfield(L, -2, "name");
        lua_pushinteger(L, lm->m->anims[i].first + 1); lua_setfield(L, -2, "first");
        lua_pushinteger(L, lm->m->anims[i].last + 1); lua_setfield(L, -2, "last");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int l_framename(lua_State *L)
{
    struct lmesh *lm = check(L);
    lua_Integer f = luaL_checkinteger(L, 2);
    if (f < 1 || f > lm->m->nframes || !lm->m->frame_names)
        return 0;
    lua_pushstring(L, lm->m->frame_names[f - 1]);
    return 1;
}

/* The positions and normals of frame a blended t of the way to frame b. */
static void blended(struct lmesh *lm, lua_State *L, int arg, const float **P, const float **N)
{
    struct mesh *m = lm->m;
    lua_Integer a = luaL_optinteger(L, arg, 1), b = luaL_optinteger(L, arg + 1, a);
    lua_Number t = luaL_optnumber(L, arg + 2, 0);
    if (a < 1) a = 1;
    if (a > m->nframes) a = m->nframes;
    if (b < 1) b = 1;
    if (b > m->nframes) b = m->nframes;
    size_t nv = (size_t)m->nverts * 3;
    const float *pa = m->pos + (a - 1) * nv, *na = m->nrm + (a - 1) * nv;
    if (a == b || t <= 0) {
        *P = pa;
        *N = na;
        return;
    }
    const float *pb = m->pos + (b - 1) * nv, *nb = m->nrm + (b - 1) * nv;
    if (t >= 1) {
        *P = pb;
        *N = nb;
        return;
    }
    float ft = (float)t, fs = 1 - ft;
    for (size_t i = 0; i < nv; i++) {
        lm->tmp_pos[i] = pa[i] * fs + pb[i] * ft;
        lm->tmp_nrm[i] = na[i] * fs + nb[i] * ft;      /* GL_NORMALIZE evens them out */
    }
    *P = lm->tmp_pos;
    *N = lm->tmp_nrm;
}

/* m:draw([frame [, next [, t [, opts]]]]): opts.textured (default true),
   opts.color = 0xRRGGBB to draw everything in one colour, untextured
   (for wireframes). */
static int l_draw(lua_State *L)
{
    struct lmesh *lm = check(L);
    need_context(L);
    int textured = 1, plain = 0;
    float pc[4] = { 1, 1, 1, 1 };
    /* the options first: reading them may run Lua (a metatable), which
       could close the mesh; so the mesh is looked at only after */
    if (lua_istable(L, 5)) {
        lua_getfield(L, 5, "textured");
        if (!lua_isnil(L, -1))
            textured = lua_toboolean(L, -1);
        lua_getfield(L, 5, "color");
        if (lua_isinteger(L, -1)) {
            lua_Integer c = lua_tointeger(L, -1);
            plain = 1;
            pc[0] = ((c >> 16) & 255) / 255.0f;
            pc[1] = ((c >> 8) & 255) / 255.0f;
            pc[2] = (c & 255) / 255.0f;
        }
        lua_pop(L, 2);
    }
    lm = check(L);
    struct mesh *m = lm->m;
    const float *P, *N;
    blended(lm, L, 2, &P, &N);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, P);
    glNormalPointer(GL_FLOAT, 0, N);
    int use_uv = m->uv && textured && !plain;
    if (use_uv) {
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, 0, m->uv);
    }
    for (int i = 0; i < m->nparts; i++) {
        struct mesh_part *p = &m->parts[i];
        if (use_uv && p->gltex) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, p->gltex);
            if (lm->tex_alpha[i]) {
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER, 0.5f);
            } else {
                glDisable(GL_ALPHA_TEST);
            }
        } else {
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_ALPHA_TEST);
        }
        if (plain) {
            glColor4fv(pc);
        } else {
            glColor4fv(p->color);
            if (p->color[3] < 1) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            } else {
                glDisable(GL_BLEND);
            }
        }
        glDrawArrays(GL_TRIANGLES, p->first, p->count);
    }
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    if (!plain)
        glDisable(GL_BLEND);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    return 0;
}

/* m:drawnormals(frame, next, t, length): a line out of every vertex. */
static int l_drawnormals(lua_State *L)
{
    struct lmesh *lm = check(L);
    need_context(L);
    const float *P, *N;
    blended(lm, L, 2, &P, &N);
    float len = (float)luaL_optnumber(L, 5, 0.1);
    glBegin(GL_LINES);
    for (int i = 0; i < lm->m->nverts; i++) {
        const float *p = P + i * 3, *n = N + i * 3;
        glVertex3f(p[0], p[1], p[2]);
        glVertex3f(p[0] + n[0] * len, p[1] + n[1] * len, p[2] + n[2] * len);
    }
    glEnd();
    return 0;
}

/* m:settexture(path): one texture for every part (an MD2 skin the
   model's own names did not find). true, or nil and why. */
static int l_settexture(lua_State *L)
{
    struct lmesh *lm = check(L);
    const char *path = luaL_checkstring(L, 2);
    need_context(L);
    char err[160];
    int alpha = 0;
    GLuint id = texture_from_file(path, &alpha, err, sizeof err);
    if (!id) {
        lua_pushnil(L);
        lua_pushstring(L, err);
        return 2;
    }
    drop_textures(lm);
    /* every part holds the same texture; deleting a name twice is harmless */
    for (int i = 0; i < lm->m->nparts; i++) {
        struct mesh_part *p = &lm->m->parts[i];
        snprintf(p->texfile, sizeof p->texfile, "%s", path);
        p->gltex = id;
        lm->tex_alpha[i] = (unsigned char)alpha;
    }
    lm->textures_failed = 0;
    lm->tex_error[0] = 0;
    lua_pushboolean(L, 1);
    return 1;
}

static int l_close(lua_State *L)
{
    return l_gc(L);
}

static int l_tostring(lua_State *L)
{
    struct lmesh *lm = luaL_checkudata(L, 1, MESH_MT);
    if (lm->m)
        lua_pushfstring(L, "mesh (%s, %d triangles)", lm->m->format, lm->m->nverts / 3);
    else
        lua_pushliteral(L, "mesh (closed)");
    return 1;
}

int luaopen_mesh(lua_State *L)
{
    static const luaL_Reg methods[] = {
        { "info", l_info }, { "parts", l_parts }, { "anims", l_anims },
        { "framename", l_framename }, { "draw", l_draw }, { "drawnormals", l_drawnormals },
        { "settexture", l_settexture }, { "close", l_close }, { NULL, NULL },
    };
    luaL_newmetatable(L, MESH_MT);
    luaL_newlib(L, methods);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, l_tostring);
    lua_setfield(L, -2, "__tostring");
    lua_pop(L, 1);

    static const luaL_Reg funcs[] = { { "load", l_load }, { NULL, NULL } };
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "MD2, OBJ, FBX");
    lua_setfield(L, -2, "formats");
    return 1;
}
