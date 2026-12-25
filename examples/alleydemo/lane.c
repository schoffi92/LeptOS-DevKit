/*
 * lane.c - level 4, "Overgrown Lane": a cobbled lane in late sun, ivy on
 * the walls and red trees leaning over it. Light falls through the leaves
 * in beams full of dust, giant mushrooms grow between the stones, and the
 * lane opens into a clearing where a mossy fountain glows.
 *
 * What it draws with:
 * - vertex arrays: the ground as one interleaved array with colours
 *   (glInterleavedArrays GL_T2F_C4F_N3F_V3F, glDrawElements), the leaves as
 *   separate vertex, normal, colour and texture coordinate arrays
 *   (glDrawArrays, a range for each tree, swaying);
 * - alpha-tested, mipmapped leaves, ivy, flowers and railings;
 * - beams of light: quads turned about their axis to face the camera,
 *   added; dust brighter inside them;
 * - the sun's glow and lens flares, drawn only when the depth buffer says
 *   nothing hides the sun (glReadPixels of GL_DEPTH_COMPONENT);
 * - falling water: a texture scrolled by the texture matrix on a quadric;
 * - a warm sun, a blue sky fill, a teal light in the fountain, a lamp;
 *   linear fog as haze; evaluated mushroom caps (util.c).
 */
#include "demo.h"

#include <math.h>
#include <stdlib.h>

#define AX 3.5f
#define WALL_END -34.0f
#define FOUNTAIN_Z -50.0f

static GLuint t_cobble, t_wall, t_leaf, t_bark, t_rail, t_water, t_flower, t_soft, t_spots, t_dice;
static GLuint l_static;

static const vec3 sun_dir = { 0.40f, 0.55f, -0.73f };     /* towards the sun */

static const vec3 cam_path[] = {
    { 0.4f, 1.65f, 5.0f }, { -0.5f, 1.65f, -6.0f }, { 0.4f, 1.65f, -16.0f },
    { -0.2f, 1.65f, -26.0f }, { 0.1f, 1.6f, -34.0f }, { 0.0f, 1.6f, -39.5f },
};
#define CAM_POINTS ((int)(sizeof cam_path / sizeof cam_path[0]))

/* ---- the ground: one interleaved array ------------------------------------- */

#define GX 20               /* x from -10 to 10, a metre a cell */
#define GZ 66               /* z from 6 to -60 */
static GLfloat ground_v[(GX + 1) * (GZ + 1)][12];   /* T2F C4F N3F V3F */
static GLushort ground_i[GX * GZ * 6];

static void build_ground(void)
{
    for (int j = 0; j <= GZ; j++)
        for (int i = 0; i <= GX; i++) {
            float x = -10.0f + i, z = 6.0f - j;
            float bump = 0.04f * (fbm(x * 0.7f, z * 0.7f, 2, 0, 3) - 0.5f);
            /* Grey-brown stones in the lane, moss out in the clearing. */
            float moss = smooth01((-z + WALL_END + 2) / 6.0f);
            moss = moss > smooth01((fabsf(x) - 2.5f) / 2) * 0.6f ? moss : smooth01((fabsf(x) - 2.5f) / 2) * 0.6f;
            if (z > WALL_END)
                moss = 0.15f * fbm(x, z, 2, 0, 8);
            GLfloat *v = ground_v[j * (GX + 1) + i];
            v[0] = x / 2;
            v[1] = z / 2;
            v[2] = 1 - 0.62f * moss;
            v[3] = 0.95f - 0.4f * moss;
            v[4] = 0.88f - 0.65f * moss;
            v[5] = 1;
            v[6] = 0; v[7] = 1; v[8] = 0;
            v[9] = x; v[10] = bump; v[11] = z;
        }
    int n = 0;
    for (int j = 0; j < GZ; j++)
        for (int i = 0; i < GX; i++) {
            GLushort a = (GLushort)(j * (GX + 1) + i), b = a + 1;
            GLushort c = (GLushort)(a + GX + 1), d = c + 1;
            ground_i[n++] = a; ground_i[n++] = c; ground_i[n++] = b;
            ground_i[n++] = b; ground_i[n++] = c; ground_i[n++] = d;
        }
}

static void draw_ground(void)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_cobble);
    glInterleavedArrays(GL_T2F_C4F_N3F_V3F, 0, ground_v);
    glDrawElements(GL_TRIANGLES, GX * GZ * 6, GL_UNSIGNED_SHORT, ground_i);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisable(GL_TEXTURE_2D);
}

/* ---- leaves: separate arrays, a range for each tree ------------------------------- */

struct tree { float x, z, trunk, cy, radius; int leaves; float hue; };
static const struct tree trees[] = {
    /* Behind the walls, leaning over the lane. */
    { -5.5f, -9, 0, 10.0f, 4.5f, 60, 0.0f },  { 5.5f, -15, 0, 9.0f, 4.8f, 64, 0.6f },
    { -5.5f, -21, 0, 9.5f, 4.6f, 64, 0.3f },  { 5.5f, -27, 0, 9.5f, 4.8f, 64, 0.1f },
    { -5.0f, -31, 0, 8.5f, 4.4f, 60, 0.8f },
    /* In the clearing, with trunks. */
    { -5.5f, -41, 7.5f, 8.0f, 4.0f, 52, 0.2f }, { 5.8f, -45, 8.5f, 9.0f, 4.4f, 52, 0.0f },
    { -4.5f, -56, 9.0f, 9.5f, 4.6f, 52, 0.7f }, { 4.2f, -57, 8.0f, 8.5f, 4.2f, 52, 0.4f },
    { 0.5f, -61, 10.0f, 10.5f, 5.0f, 56, 0.5f },
};
#define TREES ((int)(sizeof trees / sizeof trees[0]))
#define IVY 70
#define MAX_CARDS 800

static GLfloat leaf_pos[MAX_CARDS * 4][3], leaf_nrm[MAX_CARDS * 4][3], leaf_tc[MAX_CARDS * 4][2];
static GLubyte leaf_col[MAX_CARDS * 4][4];
static int tree_first[TREES + 1];
static int ivy_first, ivy_count;

static int card(int n, vec3 c, vec3 a, vec3 b, vec3 normal, float r, float g, float bl)
{
    /* A leaf card: centre c, half-axes a and b. */
    static const float tc[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    static const float sa[4] = { -1, 1, 1, -1 }, sb[4] = { -1, -1, 1, 1 };
    for (int k = 0; k < 4; k++) {
        int v = n * 4 + k;
        leaf_pos[v][0] = c.x + a.x * sa[k] + b.x * sb[k];
        leaf_pos[v][1] = c.y + a.y * sa[k] + b.y * sb[k];
        leaf_pos[v][2] = c.z + a.z * sa[k] + b.z * sb[k];
        leaf_nrm[v][0] = normal.x;
        leaf_nrm[v][1] = normal.y;
        leaf_nrm[v][2] = normal.z;
        leaf_tc[v][0] = tc[k][0];
        leaf_tc[v][1] = tc[k][1];
        leaf_col[v][0] = (GLubyte)(clampf(r, 0, 1) * 255);
        leaf_col[v][1] = (GLubyte)(clampf(g, 0, 1) * 255);
        leaf_col[v][2] = (GLubyte)(clampf(bl, 0, 1) * 255);
        leaf_col[v][3] = 255;
    }
    return n + 1;
}

static void leaf_tint(float hue, unsigned s, float *r, float *g, float *b)
{
    /* Autumn: crimson, orange, amber, a little green. */
    float h = hue + (hashf(s) - 0.5f) * 0.5f;
    h -= floorf(h);
    if (h < 0.35f) { *r = 0.85f; *g = 0.18f + h * 0.4f; *b = 0.12f; }
    else if (h < 0.7f) { *r = 0.95f; *g = 0.45f + (h - 0.35f) * 0.8f; *b = 0.15f; }
    else { *r = 0.45f; *g = 0.7f; *b = 0.25f; }
}

static void build_leaves(void)
{
    int n = 0;
    for (int t = 0; t < TREES; t++) {
        const struct tree *tr = &trees[t];
        tree_first[t] = n * 4;
        for (int i = 0; i < tr->leaves && n < MAX_CARDS; i++) {
            unsigned s = (unsigned)(t * 1000 + i * 7);
            /* A point in a flattened ellipsoid; the canopy reaches towards the lane. */
            float u = hashf(s) * 6.2831853f, v = acosf(2 * hashf(s + 1) - 1), r = cbrtf(hashf(s + 2));
            vec3 off = v3(sinf(v) * cosf(u) * tr->radius * r, cosf(v) * tr->radius * 0.6f * r,
                          sinf(v) * sinf(u) * tr->radius * r);
            if (tr->trunk == 0)
                off.x -= (tr->x > 0 ? 1 : -1) * 1.5f;
            vec3 c = v3(off.x, tr->cy + off.y, off.z);  /* relative to the trunk */
            float sz = 1.0f + hashf(s + 3) * 0.7f, a1 = hashf(s + 4) * 6.2831853f, a2 = hashf(s + 5) * 1.2f - 0.6f;
            vec3 a = v3(cosf(a1) * sz, sinf(a2) * sz * 0.5f, sinf(a1) * sz);
            vec3 b = v3(-sinf(a1) * sz * sinf(a2), cosf(a2) * sz, cosf(a1) * sz * sinf(a2));
            vec3 nn = v3_norm(v3(off.x, off.y + tr->radius * 0.8f, off.z));
            float cr, cg, cb;
            leaf_tint(tr->hue, s + 6, &cr, &cg, &cb);
            n = card(n, c, a, b, nn, cr, cg, cb);
        }
    }
    tree_first[TREES] = n * 4;
    /* Ivy hanging down the walls, from their tops. */
    ivy_first = n * 4;
    for (int i = 0; i < IVY && n < MAX_CARDS; i++) {
        unsigned s = (unsigned)(9000 + i * 5);
        float side = (i & 1) ? 1 : -1, z = 3 - hashf(s) * 36;
        float top = side < 0 ? 9.0f : 8.0f, y = top - hashf(s + 1) * 4.5f;
        float sz = 0.6f + hashf(s + 2) * 0.5f;
        vec3 c = v3(side * (AX - 0.06f - hashf(s + 3) * 0.1f), y, z);
        float g = 0.55f + 0.3f * hashf(s + 4);
        n = card(n, c, v3(0, 0, sz), v3(0, sz * 1.3f, 0), v3(-side, 0.3f, 0), 0.35f + 0.3f * hashf(s + 5), g,
                 0.2f);
    }
    ivy_count = n * 4 - ivy_first;
}

static void draw_leaves(double t)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_leaf);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.45f);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, leaf_pos);
    glNormalPointer(GL_FLOAT, 0, leaf_nrm);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, leaf_col);
    glTexCoordPointer(2, GL_FLOAT, 0, leaf_tc);
    for (int i = 0; i < TREES; i++) {
        glPushMatrix();
        glTranslatef(trees[i].x, 0, trees[i].z);
        glRotatef(1.5f * sinf((float)t * 0.9f + i * 1.7f), 0, 0, 1);    /* the wind */
        glRotatef(1.0f * sinf((float)t * 0.7f + i), 1, 0, 0);
        glDrawArrays(GL_QUADS, tree_first[i], tree_first[i + 1] - tree_first[i]);
        glPopMatrix();
    }
    glDrawArrays(GL_QUADS, ivy_first, ivy_count);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
}

/* ---- textures ------------------------------------------------------------- */

static GLuint make_cobble(void)
{
    /* Stones: the nearest of jittered points on an 8x8 grid that wraps. */
    struct img im = img_new(256, 256);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            float fx = x / 32.0f, fy = y / 32.0f, d1 = 9, d2 = 9;
            int best = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) {
                    int cx = (int)floorf(fx) + i, cy = (int)floorf(fy) + j;
                    int wx = (cx + 8) % 8, wy = (cy + 8) % 8;
                    unsigned h = (unsigned)(wy * 8 + wx);
                    float px = cx + 0.2f + 0.6f * hashf(h * 2 + 11), py = cy + 0.2f + 0.6f * hashf(h * 2 + 12);
                    float d = sqrtf((fx - px) * (fx - px) + (fy - py) * (fy - py));
                    if (d < d1) { d2 = d1; d1 = d; best = (int)h; }
                    else if (d < d2) d2 = d;
                }
            float edge = d2 - d1;
            float n = fbm(x / 8.0f, y / 8.0f, 3, 32, 4);
            float tone = 0.45f + 0.25f * hashf(best + 77);
            float v = tone * (0.55f + 0.45f * smooth01(edge / 0.18f)) * (0.85f + 0.3f * n);
            float r = v * 1.05f, g = v * 0.95f, b = v * 0.85f;
            if (edge < 0.06f) {             /* moss and dirt between the stones */
                r = 0.2f; g = 0.24f; b = 0.12f;
            }
            img_set(&im, x, y, r, g, b, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_wall(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++) {
        int row = y / 8;
        for (int x = 0; x < 128; x++) {
            int xs = (x + (row & 1) * 12) % 128;
            int mortar = y % 8 == 0 || xs % 24 == 0;
            float n = fbm(x / 16.0f, y / 16.0f, 4, 8, 31);
            float stain = fbm(x / 64.0f, y / 128.0f, 3, 2, 17);
            float v = mortar ? 0.35f : 0.55f + 0.2f * (hashf(row * 17 + xs / 24) - 0.5f);
            v *= (0.7f + 0.4f * n) * (0.6f + 0.6f * stain);
            img_set(&im, x, y, v * 1.1f, v * 0.85f, v * 0.7f, 1);
        }
    }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_leaf(void)
{
    /* A cluster of leaves, white-ish (the colour array tints them), clear
     * around: for the alpha test. */
    struct img im = img_new(128, 128);
    for (int i = 0; i < 16; i++) {
        float cx = 20 + hashf(i * 4) * 88, cy = 20 + hashf(i * 4 + 1) * 88;
        float a = hashf(i * 4 + 2) * 6.2831853f, len = 16 + hashf(i * 4 + 3) * 10;
        float ca = cosf(a), sa = sinf(a), shade = 0.7f + 0.3f * hashf(i + 50);
        for (int y = (int)(cy - len); y <= cy + len; y++)
            for (int x = (int)(cx - len); x <= cx + len; x++) {
                if (x < 0 || y < 0 || x > 127 || y > 127)
                    continue;
                float u = ((x - cx) * ca + (y - cy) * sa) / len, v = (-(x - cx) * sa + (y - cy) * ca) / len;
                float wdt = 0.42f * (1 - u * u);
                if (fabsf(u) < 1 && fabsf(v) < wdt) {
                    float vein = fabsf(v) < 0.04f ? 0.75f : 1;
                    float l = shade * vein * (0.85f + 0.15f * u);
                    img_set(&im, x, y, l, l, l, 1);
                }
            }
    }
    return tex_from(&im, TEX_MIPMAP | TEX_CLAMP);
}

static GLuint make_bark(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = fbm(x / 4.0f, y / 32.0f, 4, 16, 9);
            float v = 0.18f + 0.25f * n;
            img_set(&im, x, y, v * 1.1f, v * 0.85f, v * 0.75f, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_rail(void)
{
    /* Iron railings: bars with points on top, a rail along. */
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int xb = x % 16;
            int bar = xb >= 6 && xb <= 9 && y < 56;
            int tip = y >= 54 && abs(xb - 7) <= (62 - y) / 2 && y < 63;
            int rail = (y >= 6 && y <= 9) || (y >= 46 && y <= 49);
            img_set(&im, x, y, 0.08f, 0.08f, 0.09f, bar || tip || rail ? 1 : 0);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_water(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float s = fbm(x / 2.0f, y / 16.0f, 3, 32, 44);
            float a = smooth01((s - 0.35f) / 0.4f);
            img_set(&im, x, y, 0.7f + 0.3f * a, 1, 1, a);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_flower(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (x - 31.5f) / 32, dy = (y - 40.0f) / 24;
            float a = atan2f(dy, dx), r = sqrtf(dx * dx + dy * dy);
            int petal = y > 30 && r < 0.55f + 0.35f * fabsf(cosf(a * 2.5f));
            int stem = abs(x - 32) <= 1 && y <= 32;
            int leaf = y > 8 && y < 22 && abs(x - 32 - (y - 8)) < 3;
            if (petal)
                img_set(&im, x, y, 0.85f + 0.15f * (1 - r), 0.08f, 0.12f, 1);
            else if (stem || leaf)
                img_set(&im, x, y, 0.2f, 0.45f, 0.15f, 1);
        }
    return tex_from(&im, TEX_MIPMAP | TEX_CLAMP);
}

static GLuint make_spots(void)
{
    struct img im = img_new(128, 128);
    for (int i = 0; i < 10; i++) {
        float cx = hashf(i * 3 + 101) * 128, cy = 14 + hashf(i * 3 + 102) * 90;
        float r = 5 + hashf(i * 3 + 103) * 7;
        for (int y = (int)(cy - r - 2); y <= cy + r + 2; y++)
            for (int x = (int)(cx - r - 2); x <= cx + r + 2; x++) {
                float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy) * 1.4f);
                if (d < r)
                    img_set(&im, x, y, 1, 0.92f, 0.8f, clampf(r - d, 0, 1));
            }
    }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_dice(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = 0.85f - 0.1f * fbm(x / 8.0f, y / 8.0f, 2, 8, 5);
            static const int pips[5][2] = { { 16, 16 }, { 48, 16 }, { 32, 32 }, { 16, 48 }, { 48, 48 } };
            for (int k = 0; k < 5; k++)
                if ((x - pips[k][0]) * (x - pips[k][0]) + (y - pips[k][1]) * (y - pips[k][1]) < 40)
                    v = 0.12f;
            if (x < 2 || y < 2 || x > 61 || y > 61)
                v *= 0.7f;
            img_set(&im, x, y, v, v * 0.96f, v * 0.88f, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

/* ---- the lane, the clearing: a display list -------------------------------------- */

static void facade(float side, float z0, float z1, float h, float r, float g, float b)
{
    float dz = z1 - z0;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_wall);
    glColor3f(r, g, b);
    float x = side * AX;
    if (side < 0)
        quad_grid(v3(x, 0, z0), v3(0, 0, dz), v3(0, h, 0), (int)fabsf(dz), (int)h, fabsf(dz) / 3, h / 3);
    else
        quad_grid(v3(x, 0, z1), v3(0, 0, -dz), v3(0, h, 0), (int)fabsf(dz), (int)h, fabsf(dz) / 3, h / 3);
    glDisable(GL_TEXTURE_2D);
    /* The end towards the clearing, a cornice, a gable. */
    glColor3f(r * 0.7f, g * 0.7f, b * 0.7f);
    box(side < 0 ? -9 : AX, 0, z1 - 0.01f, side < 0 ? -AX : 9, h, z1 + 0.01f, 1);
    glColor3f(r * 0.55f, g * 0.5f, b * 0.5f);
    box(side < 0 ? x - 0.4f : x - 0.4f, h - 0.4f, z1, side < 0 ? x + 0.4f : x + 0.4f, h, z0, 1);
    glColor3f(0.3f, 0.18f, 0.16f);
    float zm = (z0 + z1) / 2, half = fabsf(dz) / 2;
    glBegin(GL_TRIANGLES);
    glNormal3f(-side, 0, 0);
    glVertex3f(x, h, zm - half * 0.6f);
    glVertex3f(x, h, zm + half * 0.6f);
    glVertex3f(x, h + 2.8f, zm);
    glEnd();

    /* Windows: some lit warm, with a ledge; a balcony now and then. */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    float n = -side, wx = x + n * 0.01f;
    for (float y = 2.8f; y + 1.9f < h - 0.5f; y += 3.0f)
        for (float z = z0 - 1.6f; z > z1 + 1.2f; z -= 3.2f) {
            unsigned hs = hash32((unsigned)(-z * 10) * 13 + (unsigned)(y * 10) + (side < 0 ? 5 : 9));
            int lit = (hs & 3) == 0;
            glDisable(GL_LIGHTING);
            glColor3f(0.12f, 0.08f, 0.07f);
            glBegin(GL_QUADS);
            glVertex3f(wx, y - 0.12f, z + 0.62f); glVertex3f(wx, y - 0.12f, z - 0.62f);
            glVertex3f(wx, y + 1.85f, z - 0.62f); glVertex3f(wx, y + 1.85f, z + 0.62f);
            glEnd();
            wx += n * 0.005f;
            glBegin(GL_QUADS);
            if (lit) glColor3f(1, 0.7f, 0.3f); else glColor3f(0.08f, 0.1f, 0.13f);
            glVertex3f(wx, y, z + 0.5f); glVertex3f(wx, y, z - 0.5f);
            if (lit) glColor3f(1, 0.85f, 0.5f); else glColor3f(0.2f, 0.25f, 0.3f);
            glVertex3f(wx, y + 1.7f, z - 0.5f); glVertex3f(wx, y + 1.7f, z + 0.5f);
            glEnd();
            wx -= n * 0.005f;
            glEnable(GL_LIGHTING);
            glColor3f(r * 0.6f, g * 0.55f, b * 0.5f);
            box(side < 0 ? x : x - 0.15f, y - 0.2f, z - 0.75f, side < 0 ? x + 0.15f : x, y - 0.08f, z + 0.75f, 1);
            if ((hs >> 4) % 5 == 0 && y > 4) {      /* a balcony with railings */
                glColor3f(0.25f, 0.22f, 0.2f);
                box(side < 0 ? x : x - 0.8f, y - 0.25f, z - 1.0f, side < 0 ? x + 0.8f : x, y - 0.12f, z + 1.0f, 1);
                glDisable(GL_LIGHTING);
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, t_rail);
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER, 0.5f);
                glColor3f(1, 1, 1);
                float ex = x + n * 0.8f;
                glBegin(GL_QUADS);
                glTexCoord2f(0, 0); glVertex3f(ex, y - 0.12f, z - 1.0f);
                glTexCoord2f(2, 0); glVertex3f(ex, y - 0.12f, z + 1.0f);
                glTexCoord2f(2, 1); glVertex3f(ex, y + 0.9f, z + 1.0f);
                glTexCoord2f(0, 1); glVertex3f(ex, y + 0.9f, z - 1.0f);
                glEnd();
                glDisable(GL_ALPHA_TEST);
                glDisable(GL_TEXTURE_2D);
                glEnable(GL_LIGHTING);
            }
        }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

static void railing(float x0, float z0, float x1, float z1, float h)
{
    float len = sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_rail);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor3f(1, 1, 1);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);           glVertex3f(x0, 0, z0);
    glTexCoord2f(len / 1.2f, 0);  glVertex3f(x1, 0, z1);
    glTexCoord2f(len / 1.2f, 1);  glVertex3f(x1, h, z1);
    glTexCoord2f(0, 1);           glVertex3f(x0, h, z0);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_LIGHTING);
}

static void street_lamp(float x, float z)
{
    glColor3f(0.08f, 0.08f, 0.09f);
    glPushMatrix();
    glTranslatef(x, 0, z);
    glRotatef(-90, 1, 0, 0);
    gluCylinder(quadric(), 0.09, 0.06, 3.2, 8, 1);
    glTranslatef(0, 0, 3.2f);
    gluCylinder(quadric(), 0.18, 0.25, 0.5, 6, 1);
    glTranslatef(0, 0, 0.5f);
    gluCylinder(quadric(), 0.28, 0.0, 0.3, 6, 1);
    glPopMatrix();
}

static void build_static(void)
{
    l_static = glGenLists(1);
    glNewList(l_static, GL_COMPILE);
    facade(-1, 6, -9, 10, 0.9f, 0.75f, 0.62f);
    facade(-1, -9, -22, 12, 0.85f, 0.8f, 0.8f);
    facade(-1, -22, WALL_END, 9, 1.0f, 0.9f, 0.7f);
    facade(1, 6, -12, 11, 0.55f, 0.5f, 0.55f);
    facade(1, -12, -24, 9, 0.8f, 0.7f, 0.65f);
    facade(1, -24, WALL_END, 12, 0.55f, 0.55f, 0.6f);
    /* Kerbs. */
    glColor3f(0.5f, 0.47f, 0.42f);
    box(-AX, 0, WALL_END, -AX + 0.6f, 0.15f, 6, 1);
    box(AX - 0.6f, 0, WALL_END, AX, 0.15f, 6, 1);
    railing(-AX + 0.55f, -2, -AX + 0.55f, -8, 1.1f);
    railing(AX - 0.55f, -27, AX - 0.55f, -33, 1.1f);
    street_lamp(-AX + 0.4f, -10);
    street_lamp(AX - 0.4f, -21);
    /* A giant die, dropped in the lane. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_dice);
    glColor3f(1, 1, 1);
    glPushMatrix();
    glTranslatef(-2.0f, 0, -14.5f);
    glRotatef(24, 0, 1, 0);
    box(-0.7f, 0, -0.7f, 0.7f, 1.4f, 0.7f, 1.4f);
    glPopMatrix();
    glDisable(GL_TEXTURE_2D);
    /* Tree trunks in the clearing. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_bark);
    for (int i = 0; i < TREES; i++) {
        if (trees[i].trunk == 0)
            continue;
        glColor3f(1, 1, 1);
        glPushMatrix();
        glTranslatef(trees[i].x, 0, trees[i].z);
        glRotatef(-90, 1, 0, 0);
        glRotatef((trees[i].x > 0 ? -1 : 1) * 6, 0, 1, 0);
        gluCylinder(quadric(), 0.55, 0.25, trees[i].trunk, 10, 4);
        for (int k = 0; k < 3; k++) {              /* roots */
            glPushMatrix();
            glRotatef(k * 120 + i * 30.0f, 0, 0, 1);
            glRotatef(60, 1, 0, 0);
            gluCylinder(quadric(), 0.28, 0.05, 1.4, 6, 1);
            glPopMatrix();
        }
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);
    /* Distant trees in the haze, beyond the clearing. */
    for (int i = 0; i < 14; i++) {
        float x = -20 + i * 3.1f, z = -68 - hashf(i + 60) * 10, hgt = 7 + hashf(i + 61) * 5;
        glColor3f(0.18f, 0.12f, 0.1f);
        glPushMatrix();
        glTranslatef(x, 0, z);
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), 0.4, 0.25, hgt, 6, 1);
        glPopMatrix();
        glColor3f(0.35f + 0.25f * hashf(i + 62), 0.22f, 0.12f);
        glPushMatrix();
        glTranslatef(x, hgt, z);
        glScalef(3.2f, 2.6f, 3.2f);
        gluSphere(quadric(), 1, 10, 6);
        glPopMatrix();
    }
    glEndList();
}

/* ---- what moves ------------------------------------------------------------ */

struct mush { float x, z, height, R; };
static const struct mush mushrooms[] = {
    { 2.6f, -17.5f, 1.6f, 0.9f }, { 2.9f, -18.6f, 0.8f, 0.5f }, { -2.7f, -25, 2.2f, 1.2f },
    { -6.0f, -37, 2.8f, 1.6f },   { 7.0f, -40, 3.6f, 2.0f },    { 2.8f, -47, 1.4f, 0.9f },
    { -3.0f, -52, 1.2f, 0.7f },
};
#define MUSHROOMS ((int)(sizeof mushrooms / sizeof mushrooms[0]))

static void draw_mushrooms(void)
{
    glEnable(GL_AUTO_NORMAL);
    glEnable(GL_MAP2_VERTEX_3);
    glEnable(GL_MAP2_TEXTURE_COORD_2);
    glMapGrid2f(8, 0, 1, 6, 0, 1);
    GLfloat spec[4] = { 0.5f, 0.45f, 0.4f, 1 }, none[4] = { 0, 0, 0, 1 };
    for (int i = 0; i < MUSHROOMS; i++) {
        const struct mush *m = &mushrooms[i];
        glPushMatrix();
        glTranslatef(m->x, 0, m->z);
        glRotatef((i & 1 ? 1 : -1) * 7.0f, 0, 0, 1);
        glColor3f(0.92f, 0.85f, 0.72f);
        glPushMatrix();
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), m->R * 0.24f, m->R * 0.17f, m->height, 10, 2);
        glPopMatrix();
        glTranslatef(0, m->height, 0);
        glColor3f(0.55f, 0.3f, 0.25f);
        glPushMatrix();
        glTranslatef(0, -0.08f * m->R, 0);
        glRotatef(90, 1, 0, 0);
        gluDisk(quadric(), m->R * 0.17f, m->R * 0.98f, 16, 1);
        glPopMatrix();
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, t_spots);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_DECAL);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 30);
        glColor3f(0.85f, 0.18f, 0.1f);
        mushroom_cap(m->R, m->R * 0.55f);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, none);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }
    glDisable(GL_MAP2_TEXTURE_COORD_2);
    glDisable(GL_MAP2_VERTEX_3);
    glDisable(GL_AUTO_NORMAL);
}

static void fountain(void)
{
    glPushMatrix();
    glTranslatef(0, 0, FOUNTAIN_Z);
    glRotatef(-90, 1, 0, 0);
    glColor3f(0.45f, 0.5f, 0.42f);                  /* mossy stone */
    gluCylinder(quadric(), 2.4, 2.3, 0.7, 8, 1);
    gluCylinder(quadric(), 2.0, 2.0, 0.65, 8, 1);
    glTranslatef(0, 0, 0.7f);
    gluDisk(quadric(), 2.0, 2.4, 8, 1);
    glTranslatef(0, 0, -0.7f);
    gluCylinder(quadric(), 0.45, 0.35, 2.2, 10, 2);  /* the column */
    glTranslatef(0, 0, 2.2f);
    gluCylinder(quadric(), 0.3, 1.1, 0.45, 12, 1);   /* the bowl */
    glTranslatef(0, 0, 0.45f);
    gluDisk(quadric(), 0, 1.1, 12, 1);
    glTranslatef(0, 0, 0.0f);
    gluCylinder(quadric(), 0.2, 0.12, 0.8, 8, 1);
    glTranslatef(0, 0, 0.8f);
    gluSphere(quadric(), 0.32, 12, 8);
    glPopMatrix();
}

static void water(double t)
{
    /* The sheet falling from the bowl, its texture scrolled down; the pool. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_water);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glScalef(6, 1.5f, 1);
    glTranslatef(0, (float)t * 1.4f, 0);
    glMatrixMode(GL_MODELVIEW);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glColor4f(0.5f, 1, 0.95f, 0.45f);
    glPushMatrix();
    glTranslatef(0, 2.62f, FOUNTAIN_Z);
    glRotatef(90, 1, 0, 0);
    gluCylinder(quadric(), 1.12, 1.6, 2.0, 24, 1);
    glPopMatrix();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glTranslatef(0.5f, 0.5f, 0);
    glRotatef((float)t * 12, 0, 0, 1);
    glScalef(3, 3, 1);
    glMatrixMode(GL_MODELVIEW);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.3f, 0.9f, 0.85f, 0.75f);
    glPushMatrix();
    glTranslatef(0, 0.6f, FOUNTAIN_Z);
    glRotatef(-90, 1, 0, 0);
    gluDisk(quadric(), 0, 2.0, 24, 2);
    glPopMatrix();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D);
}

static void flowers(vec3 right)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_flower);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glColor3f(1, 1, 1);
    glBegin(GL_QUADS);
    for (int i = 0; i < 110; i++) {
        float z = -30 - hashf(i * 3 + 400) * 26;
        float side = (i & 1) ? 1 : -1, x = side * (2.6f + hashf(i * 3 + 401) * 6);
        if (fabsf(z - FOUNTAIN_Z) < 3 && fabsf(x) < 3)
            continue;
        float s = 0.16f + hashf(i * 3 + 402) * 0.14f;
        vec3 r = v3_scale(v3_norm(v3(right.x, 0, right.z)), s);
        glTexCoord2f(0, 0); glVertex3f(x - r.x, 0, z - r.z);
        glTexCoord2f(1, 0); glVertex3f(x + r.x, 0, z + r.z);
        glTexCoord2f(1, 1); glVertex3f(x + r.x, 2 * s, z + r.z);
        glTexCoord2f(0, 1); glVertex3f(x - r.x, 2 * s, z - r.z);
    }
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
}

/* Beams of sunlight through the leaves: an axis along the light, a width. */
struct beam { float x, y, z, width, power; };
static const struct beam beams[] = {
    { 4.4f, 12.5f, -9, 1.4f, 0.8f },  { 5.0f, 13.5f, -14, 2.4f, 1.0f }, { 4.6f, 12.5f, -18, 1.2f, 0.7f },
    { 5.2f, 14.0f, -23, 2.0f, 0.9f }, { 4.8f, 13.0f, -28, 2.8f, 1.0f }, { 5.5f, 14.5f, -33, 1.6f, 0.8f },
    { 6.0f, 15.0f, -39, 3.0f, 1.0f }, { 5.0f, 14.0f, -45, 2.2f, 0.9f }, { 6.5f, 15.5f, -51, 3.4f, 1.0f },
    { 4.5f, 14.0f, -57, 2.0f, 0.8f }, { 6.0f, 15.0f, -63, 2.8f, 0.9f },
};
#define BEAMS ((int)(sizeof beams / sizeof beams[0]))
#define BEAM_LEN 26.0f

static float in_beams(vec3 p)
{
    float best = 0;
    for (int i = 0; i < BEAMS; i++) {
        vec3 o = v3(beams[i].x, beams[i].y, beams[i].z), d = v3_sub(p, o);
        float along = -(d.x * sun_dir.x + d.y * sun_dir.y + d.z * sun_dir.z);
        if (along < 0 || along > BEAM_LEN)
            continue;
        vec3 q = v3_add(o, v3_scale(sun_dir, -along)), e = v3_sub(p, q);
        float r = sqrtf(e.x * e.x + e.y * e.y + e.z * e.z) / (beams[i].width * 0.5f);
        if (r < 1 && 1 - r > best)
            best = (1 - r) * beams[i].power;
    }
    return best;
}

static void draw_beams(vec3 eye, double t)
{
    glBegin(GL_QUADS);
    for (int i = 0; i < BEAMS; i++) {
        vec3 a = v3(beams[i].x, beams[i].y, beams[i].z);
        vec3 b = v3_add(a, v3_scale(sun_dir, -BEAM_LEN));
        vec3 mid = v3_scale(v3_add(a, b), 0.5f);
        vec3 side = v3_norm(v3_cross(sun_dir, v3_sub(eye, mid)));   /* faces the camera */
        float w = beams[i].width * 0.5f;
        float flick = 0.8f + 0.2f * sinf((float)t * 1.3f + i * 2.3f);  /* leaves moving */
        float a0 = 0.34f * beams[i].power * flick, a1 = a0 * 0.55f;
        vec3 s = v3_scale(side, w);
        glColor4f(1, 0.85f, 0.55f, 0);
        glVertex3f(a.x - s.x, a.y - s.y, a.z - s.z);
        glColor4f(1, 0.85f, 0.55f, a0);
        glVertex3f(a.x, a.y, a.z);
        glColor4f(1, 0.8f, 0.5f, a1);
        glVertex3f(b.x, b.y, b.z);
        glColor4f(1, 0.8f, 0.5f, 0);
        glVertex3f(b.x - s.x * 1.6f, b.y - s.y * 1.6f, b.z - s.z * 1.6f);
        glColor4f(1, 0.85f, 0.55f, a0);
        glVertex3f(a.x, a.y, a.z);
        glColor4f(1, 0.85f, 0.55f, 0);
        glVertex3f(a.x + s.x, a.y + s.y, a.z + s.z);
        glColor4f(1, 0.8f, 0.5f, 0);
        glVertex3f(b.x + s.x * 1.6f, b.y + s.y * 1.6f, b.z + s.z * 1.6f);
        glColor4f(1, 0.8f, 0.5f, a1);
        glVertex3f(b.x, b.y, b.z);
    }
    glEnd();
}

static void dust(double t, vec3 eye)
{
    glPointSize(2);
    glBegin(GL_POINTS);
    for (int i = 0; i < 400; i++) {
        float x = (hashf(i * 3) - 0.5f) * 7, z = eye.z + 2 - hashf(i * 3 + 1) * 22;
        float y = 0.3f + fmodf(hashf(i * 3 + 2) * 9 + (float)t * 0.05f * (1 + hashf(i)), 9);
        x += 0.3f * sinf((float)t * 0.4f + i);
        float lit = in_beams(v3(x, y, z));
        if (lit <= 0.02f)
            continue;
        float tw = 0.6f + 0.4f * sinf((float)t * 4 + i * 1.3f);
        glColor4f(1, 0.9f, 0.65f, clampf(lit * 1.5f * tw, 0, 1));
        glVertex3f(x, y, z);
    }
    /* Teal sparks over the fountain. */
    for (int i = 0; i < 60; i++) {
        float a = (float)t * (0.3f + hashf(i + 700) * 0.4f) + i;
        float r = 0.8f + hashf(i + 701) * 2.6f;
        float y = 0.8f + fmodf(hashf(i + 702) * 4 + (float)t * 0.25f, 4);
        glColor4f(0.4f, 1, 0.9f, 0.5f + 0.5f * sinf((float)t * 3 + i));
        glVertex3f(r * cosf(a), y, FOUNTAIN_Z + r * sinf(a));
    }
    glEnd();
    glPointSize(1);
}

static void lights(double t)
{
    GLfloat amb[4] = { 0.13f, 0.11f, 0.13f, 1 };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    light_point(GL_LIGHT0, sun_dir, 0, 1.6f, 1.15f, 0.65f, 0, 0);
    light_point(GL_LIGHT1, v3(-0.3f, 1, 0.2f), 0, 0.16f, 0.22f, 0.36f, 0, 0);
    float glow = 0.9f + 0.1f * sinf((float)t * 2.1f);
    light_point(GL_LIGHT2, v3(0, 1.4f, FOUNTAIN_Z), 1, 0.3f * glow, 1.3f * glow, 1.2f * glow, 0.15f, 0.06f);
    light_point(GL_LIGHT3, v3(-AX + 0.4f, 3.6f, -10), 1, 1.2f, 0.75f, 0.35f, 0.3f, 0.2f);
}

static void sky(int w, int h)
{
    ortho_begin(w, h);
    glBegin(GL_QUADS);
    glColor3f(0.42f, 0.58f, 0.82f);
    glVertex2f(0, 0);
    glVertex2f(w, 0);
    glColor3f(0.95f, 0.82f, 0.6f);
    glVertex2f(w, h * 0.55f);
    glVertex2f(0, h * 0.55f);
    glVertex2f(0, h * 0.55f);
    glVertex2f(w, h * 0.55f);
    glColor3f(0.85f, 0.7f, 0.5f);
    glVertex2f(w, h);
    glVertex2f(0, h);
    glEnd();
    ortho_end();
}

static void sun_flare(vec3 eye, int w, int h)
{
    /* Where the sun is on the screen, and whether anything is in front of
     * it: the depth buffer there still holds the clear value, 1. */
    GLdouble mv[16], pr[16], sx, sy, sz;
    GLint vp[4];
    glGetDoublev(GL_MODELVIEW_MATRIX, mv);
    glGetDoublev(GL_PROJECTION_MATRIX, pr);
    glGetIntegerv(GL_VIEWPORT, vp);
    vec3 sun = v3_add(eye, v3_scale(sun_dir, 100));
    if (!gluProject(sun.x, sun.y, sun.z, mv, pr, vp, &sx, &sy, &sz) || sz > 1 || sz < 0)
        return;
    float visible = 0;
    int n = 0;
    for (int dy = -6; dy <= 6; dy += 6)            /* a few samples: a softer edge */
        for (int dx = -6; dx <= 6; dx += 6) {
            int px = (int)sx + dx, py = (int)sy + dy;
            if (px < 0 || py < 0 || px >= w || py >= h)
                continue;
            GLfloat d;
            glReadPixels(px, py, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &d);
            visible += d >= 0.9999f;
            n++;
        }
    if (n == 0 || visible == 0)
        return;
    visible /= 9;
    ortho_begin(w, h);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    float cx = (float)sx, cy = h - (float)sy, s = h * 0.9f;
    glBegin(GL_QUADS);
    glColor4f(1, 0.9f, 0.7f, 0.9f * visible);
    glTexCoord2f(0, 0); glVertex2f(cx - s / 2, cy - s / 2);
    glTexCoord2f(1, 0); glVertex2f(cx + s / 2, cy - s / 2);
    glTexCoord2f(1, 1); glVertex2f(cx + s / 2, cy + s / 2);
    glTexCoord2f(0, 1); glVertex2f(cx - s / 2, cy + s / 2);
    /* Ghosts along the line through the centre. */
    static const float at[] = { 0.4f, 0.75f, 1.3f, 1.7f }, size[] = { 0.06f, 0.12f, 0.08f, 0.18f };
    static const float col[][3] = { { 1, 0.6f, 0.3f }, { 0.4f, 0.8f, 1 }, { 1, 0.9f, 0.5f }, { 0.6f, 1, 0.7f } };
    for (int i = 0; i < 4; i++) {
        float gx = cx + (w / 2.0f - cx) * at[i] * 1.2f, gy = cy + (h / 2.0f - cy) * at[i] * 1.2f;
        float gs = h * size[i];
        glColor4f(col[i][0], col[i][1], col[i][2], 0.25f * visible);
        glTexCoord2f(0, 0); glVertex2f(gx - gs, gy - gs);
        glTexCoord2f(1, 0); glVertex2f(gx + gs, gy - gs);
        glTexCoord2f(1, 1); glVertex2f(gx + gs, gy + gs);
        glTexCoord2f(0, 1); glVertex2f(gx - gs, gy + gs);
    }
    glEnd();
    ortho_end();
}

static void vignette(int w, int h)
{
    enum { VX = 12, VY = 8 };
    ortho_begin(w, h);
    glBegin(GL_QUADS);
    for (int j = 0; j < VY; j++)
        for (int i = 0; i < VX; i++) {
            float a[4];
            int ci[4] = { i, i + 1, i + 1, i }, cj[4] = { j, j, j + 1, j + 1 };
            float sum = 0;
            for (int k = 0; k < 4; k++) {
                float dx = 2.0f * ci[k] / VX - 1, dy = 2.0f * cj[k] / VY - 1;
                a[k] = 0.65f * smooth01((sqrtf(dx * dx * 0.7f + dy * dy) - 0.55f) / 0.7f);
                sum += a[k];
            }
            if (sum < 0.004f)
                continue;
            for (int k = 0; k < 4; k++) {
                glColor4f(0.12f, 0.05f, 0.02f, a[k]);
                glVertex2f((float)w * ci[k] / VX, (float)h * cj[k] / VY);
            }
        }
    glEnd();
    ortho_end();
}

/* ---- the level ---------------------------------------------------------------- */

static void lane_init(void)
{
    t_cobble = make_cobble();
    t_wall = make_wall();
    t_leaf = make_leaf();
    t_bark = make_bark();
    t_rail = make_rail();
    t_water = make_water();
    t_flower = make_flower();
    t_spots = make_spots();
    t_dice = make_dice();
    t_soft = tex_soft();
    build_ground();
    build_leaves();
    build_static();
}

static void lane_draw(double t, int w, int h)
{
    float x = (float)(t / LEVEL_SECONDS);
    float u = 1 - powf(1 - x, 1.4f);
    vec3 eye = path_point(cam_path, CAM_POINTS, u);
    eye.y += 0.03f * fabsf(sinf((float)t * 5.2f * (1 - x)));
    vec3 at = path_point(cam_path, CAM_POINTS, clampf(u + 0.1f, 0, 1));
    at.z -= 4;
    /* Up into the light through the leaves, midway; down to the fountain at the end. */
    float up_look = smooth01((x - 0.3f) / 0.15f) * (1 - smooth01((x - 0.6f) / 0.15f));
    at.y = 2.2f + 3.5f * up_look - 0.8f * smooth01((x - 0.8f) / 0.15f);
    at.x += 1.5f * up_look;

    glClearColor(0.85f, 0.7f, 0.5f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sky(w, h);
    glMatrixMode(GL_PROJECTION);
    gluPerspective(62, (double)w / (h > 0 ? h : 1), 0.1, 160);
    glMatrixMode(GL_MODELVIEW);
    gluLookAt(eye.x, eye.y, eye.z, at.x, at.y, at.z, 0, 1, 0);
    vec3 right, up;
    camera_axes(&right, &up);

    GLfloat fogc[4] = { 0.88f, 0.74f, 0.55f, 1 };
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 12);
    glFogf(GL_FOG_END, 80);
    glFogfv(GL_FOG_COLOR, fogc);
    glEnable(GL_FOG);

    lights(t);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);
    draw_ground();
    glCallList(l_static);
    draw_mushrooms();
    fountain();
    draw_leaves(t);
    glDisable(GL_LIGHTING);
    flowers(right);

    /* Lamp and fountain glows, the water, beams, dust: blended, last. */
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    water(t);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    glBegin(GL_QUADS);
    glColor4f(1, 0.7f, 0.35f, 0.6f);
    billboard(v3(-AX + 0.4f, 3.45f, -10), right, up, 1.4f, 1.4f);
    glColor4f(1, 0.7f, 0.35f, 0.6f);
    billboard(v3(AX - 0.4f, 3.45f, -21), right, up, 1.4f, 1.4f);
    glColor4f(0.3f, 1, 0.9f, 0.45f);
    billboard(v3(0, 1.0f, FOUNTAIN_Z), right, up, 6, 3);
    glColor4f(0.4f, 1, 0.9f, 0.7f);
    billboard(v3(0, 3.95f, FOUNTAIN_Z), right, up, 1.2f, 1.2f);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    draw_beams(eye, t);
    dust(t, eye);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);

    sun_flare(eye, w, h);
    vignette(w, h);
}

static void lane_done(void)
{
    GLuint tex[] = { t_cobble, t_wall, t_leaf, t_bark, t_rail, t_water, t_flower, t_soft, t_spots, t_dice };
    glDeleteTextures(10, tex);
    glDeleteLists(l_static, 1);
}

const struct level level_lane = {
    "OVERGROWN LANE", "LATE SUN THROUGH RED LEAVES",
    lane_init, lane_draw, lane_done,
};
