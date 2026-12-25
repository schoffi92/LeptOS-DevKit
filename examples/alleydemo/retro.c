/*
 * retro.c - level 2, "Dusk Run": the alley at sunset as a game from the
 * early 2000s would have drawn it. A blocky runner jumps crates and
 * collects gems on the way to the goal, followed by the camera.
 *
 * What it draws with:
 * - a low resolution: the scene is drawn into a corner of the window, an
 *   exact fraction of its size, copied into a texture (glCopyTexSubImage2D)
 *   and drawn back over the whole window with GL_NEAREST;
 * - before the copy, the last frame blended over the new one: the trails
 *   of the time, with no accumulation buffer;
 * - 64x64 textures with GL_NEAREST, tinted by vertex colours, lit per
 *   vertex (Gouraud) by the sun, the sky, neon signs and lanterns;
 * - linear fog in the colour of the horizon;
 * - alpha-tested textures (the fence, graffiti), glPolygonOffset decals,
 *   flat-shaded gems, a blob shadow, points for sparkles;
 * - scanlines with glPolygonStipple, and the HUD in blocks.
 */
#include "demo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define AX 4.0f
#define START 1.5           /* the runner sets off */
#define RUN 24.5            /* ... and reaches the goal 24.5 s later */
#define GEMS 23

static GLuint t_plaster, t_brick, t_shutter, t_asphalt, t_crate, t_graffiti, t_fence, t_soft;
static GLuint t_frame;      /* the low-resolution frame */
static GLuint l_static;
static double last_t = -1;

static const vec3 run_path[] = {
    { 0.0f, 0, 5 }, { 0.9f, 0, -6 }, { -1.2f, 0, -15 }, { 0.0f, 0, -24 },
    { 1.3f, 0, -33 }, { -0.6f, 0, -41 }, { 0.0f, 0, -47 }, { 0.8f, 0, -56 },
    { -0.4f, 0, -64 }, { 0.0f, 0, -71 },
};
#define RUN_POINTS ((int)(sizeof run_path / sizeof run_path[0]))

static const float jumps[] = { -24.0f, -47.0f };   /* a crate, a barrier */

/* ---- textures: 64x64, GL_NEAREST ----------------------------------------- */

static GLuint make_plaster(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = 0.82f + 0.18f * (fbm(x / 8.0f, y / 8.0f, 3, 8, 41) - 0.5f);
            v -= hashf(y * 64 + x) * 0.05f;
            if (y < 6)
                v *= 0.7f;                  /* a dirty foot, at the bottom */
            if (fbm(x / 16.0f, y / 16.0f, 3, 4, 7) > 0.68f)
                v *= 0.8f;                  /* stains */
            img_set(&im, x, y, v, v, v, 1);
        }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_brick(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++) {
        int row = y / 8;
        for (int x = 0; x < 64; x++) {
            int xs = (x + (row & 1) * 8) % 64;
            int mortar = (y % 8) == 0 || (xs % 16) == 0;
            float n = hashf(row * 9 + xs / 16) * 0.2f;
            if (mortar)
                img_set(&im, x, y, 0.75f, 0.72f, 0.66f, 1);
            else
                img_set(&im, x, y, 0.72f + n, 0.32f + n * 0.5f, 0.24f, 1);
        }
    }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_shutter(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (y % 4) == 0 ? 0.45f : (y % 4) == 1 ? 0.85f : 0.7f;
            v -= 0.1f * fbm(x / 8.0f, y / 32.0f, 2, 8, 3);
            img_set(&im, x, y, v, v, v * 1.05f, 1);
        }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_asphalt(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = 0.34f + 0.12f * (hashf(y * 64 + x + 7) - 0.5f)
                      + 0.1f * (fbm(x / 8.0f, y / 8.0f, 3, 8, 11) - 0.5f);
            if (fabsf(fbm(x / 16.0f, y / 16.0f, 3, 4, 5) - 0.5f) < 0.015f)
                v = 0.18f;                  /* cracks */
            img_set(&im, x, y, v, v * 0.97f, v * 1.05f, 1);
        }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_crate(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = 0.75f + 0.15f * (fbm(x / 32.0f, y / 4.0f, 2, 2, 9) - 0.5f);
            if (y % 16 == 0)
                v = 0.45f;                  /* planks */
            int edge = x < 6 || x > 57 || y < 6 || y > 57;
            int brace = abs(x - y) < 5 || abs(x - (63 - y)) < 5;
            if (edge || brace)
                v = 0.6f;
            if (x == 6 || x == 57 || y == 6 || y == 57)
                v = 0.35f;
            img_set(&im, x, y, v, v * 0.72f, v * 0.45f, 1);
        }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_graffiti(void)
{
    /* Fat colourful strokes with black outlines; clear around them, for
     * the alpha test. */
    struct img im = img_new(64, 32);
    static const float col[][3] = { { 1, 0.3f, 0.6f }, { 0.2f, 0.9f, 1 }, { 1, 0.85f, 0.1f } };
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float best = 9;
            int which = 0;
            for (int s = 0; s < 3; s++) {
                float cx = 12 + s * 20, cy = 16 + 5 * sinf(x * 0.25f + s * 2);
                float d = fabsf(y - cy) / 6.0f + fabsf(x - cx) / 12.0f;
                if (d < best) {
                    best = d;
                    which = s;
                }
            }
            if (best < 0.8f)
                img_set(&im, x, y, col[which][0], col[which][1], col[which][2], 1);
            else if (best < 1.05f)
                img_set(&im, x, y, 0.05f, 0.05f, 0.08f, 1);
            else
                img_set(&im, x, y, 0, 0, 0, 0);
        }
    return tex_from(&im, TEX_NEAREST);
}

static GLuint make_fence(void)
{
    struct img im = img_new(32, 32);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            int d1 = (x + y) % 16, d2 = (x - y + 32) % 16;
            int wire = d1 < 2 || d2 < 2;
            img_set(&im, x, y, 0.7f, 0.72f, 0.75f, wire ? 1 : 0);
        }
    return tex_from(&im, TEX_NEAREST);
}

/* ---- the alley: one display list -------------------------------------------- */

static void facade(float side, float z0, float z1, float xf, float h, float r, float g,
                   float b, GLuint tex, float tscale)
{
    float dz = z1 - z0;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glColor3f(r, g, b);
    int nu = (int)fabsf(dz / 2) + 1, nv = (int)(h / 2) + 1;
    if (side < 0)
        quad_grid(v3(xf, 0, z0), v3(0, 0, dz), v3(0, h, 0), nu, nv, fabsf(dz) / tscale, h / tscale);
    else
        quad_grid(v3(xf, 0, z1), v3(0, 0, -dz), v3(0, h, 0), nu, nv, fabsf(dz) / tscale, h / tscale);
    glDisable(GL_TEXTURE_2D);
    /* Its ends, where the next one stands back or forward. */
    float back = side * 8;
    glColor3f(r * 0.8f, g * 0.8f, b * 0.8f);
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glVertex3f(side < 0 ? back : xf, 0, z0);
    glVertex3f(side < 0 ? xf : back, 0, z0);
    glVertex3f(side < 0 ? xf : back, h, z0);
    glVertex3f(side < 0 ? back : xf, h, z0);
    glNormal3f(0, 0, -1);
    glVertex3f(side < 0 ? xf : back, 0, z1);
    glVertex3f(side < 0 ? back : xf, 0, z1);
    glVertex3f(side < 0 ? back : xf, h, z1);
    glVertex3f(side < 0 ? xf : back, h, z1);
    glEnd();
    /* A cornice. */
    glColor3f(r * 0.6f, g * 0.6f, b * 0.6f);
    box(side < 0 ? xf - 0.5f : xf - 0.25f, h - 0.3f, z1, side < 0 ? xf + 0.25f : xf + 0.5f, h, z0, 1);

    /* Windows: dark glass, some lit; decals pulled forward. */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    float n = side < 0 ? 1 : -1, x = xf + n * 0.01f;
    for (float y = 3.0f; y + 1.8f < h - 0.4f; y += 2.6f)
        for (float z = z0 - 1.5f; z > z1 + 1.2f; z -= 3.0f) {
            unsigned hs = hash32((unsigned)(z * 10) * 31 + (unsigned)(y * 10) + (side < 0 ? 7 : 3));
            int lit = (hs & 7) < 2;
            glDisable(GL_LIGHTING);
            glColor3f(0.12f, 0.1f, 0.14f);          /* the frame */
            glBegin(GL_QUADS);
            glVertex3f(x, y - 0.1f, z + 0.65f);
            glVertex3f(x, y - 0.1f, z - 0.65f);
            glVertex3f(x, y + 1.5f, z - 0.65f);
            glVertex3f(x, y + 1.5f, z + 0.65f);
            glEnd();
            x += n * 0.005f;
            if (lit)
                glColor3f(1, 0.82f, 0.45f);
            else
                glColor3f(0.2f, 0.26f, 0.45f);
            glBegin(GL_QUADS);
            glVertex3f(x, y, z + 0.55f);
            glVertex3f(x, y, z - 0.55f);
            glColor3f(lit ? 1 : 0.45f, lit ? 0.95f : 0.5f, lit ? 0.7f : 0.75f);
            glVertex3f(x, y + 1.4f, z - 0.55f);
            glVertex3f(x, y + 1.4f, z + 0.55f);
            glEnd();
            x -= n * 0.005f;
            glEnable(GL_LIGHTING);
        }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

static void wall_box(float side, float xf, float y, float z, float w, float h, float d)
{
    /* Something on a wall: d out from it, w along it. */
    float x0 = side < 0 ? xf : xf - d, x1 = side < 0 ? xf + d : xf;
    box(x0, y, z - w / 2, x1, y + h, z + w / 2, 1);
}

static void shutter(float side, float xf, float z, float w)
{
    float x = xf + (side < 0 ? 0.02f : -0.02f);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_shutter);
    glColor3f(0.8f, 0.85f, 0.9f);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glNormal3f(side < 0 ? 1 : -1, 0, 0);
    glBegin(GL_QUADS);
    float za = side < 0 ? z + w / 2 : z - w / 2, zb = side < 0 ? z - w / 2 : z + w / 2;
    glTexCoord2f(0, 0); glVertex3f(x, 0, za);
    glTexCoord2f(1, 0); glVertex3f(x, 0, zb);
    glTexCoord2f(1, 1); glVertex3f(x, 2.6f, zb);
    glTexCoord2f(0, 1); glVertex3f(x, 2.6f, za);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColor3f(0.3f, 0.3f, 0.35f);
    wall_box(side, xf, 2.6f, z, w + 0.2f, 0.35f, 0.3f);
}

static void graffiti(float side, float xf, float y, float z, float w)
{
    float x = xf + (side < 0 ? 0.015f : -0.015f);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_graffiti);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glColor3f(1, 1, 1);
    glNormal3f(side < 0 ? 1 : -1, 0, 0);
    float za = side < 0 ? z + w / 2 : z - w / 2, zb = side < 0 ? z - w / 2 : z + w / 2;
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(x, y, za);
    glTexCoord2f(1, 0); glVertex3f(x, y, zb);
    glTexCoord2f(1, 1); glVertex3f(x, y + w / 2, zb);
    glTexCoord2f(0, 1); glVertex3f(x, y + w / 2, za);
    glEnd();
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
}

static void crate(float x, float y, float z, float s)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_crate);
    glColor3f(1, 1, 1);
    box(x - s / 2, y, z - s / 2, x + s / 2, y + s, z + s / 2, s);
    glDisable(GL_TEXTURE_2D);
}

static void cone(float x, float z)
{
    glPushMatrix();
    glTranslatef(x, 0, z);
    glColor3f(0.2f, 0.2f, 0.2f);
    box(-0.25f, 0, -0.25f, 0.25f, 0.05f, 0.25f, 1);
    glRotatef(-90, 1, 0, 0);
    glColor3f(1, 0.45f, 0.1f);
    gluCylinder(quadric(), 0.18, 0.03, 0.7, 8, 1);
    glTranslatef(0, 0, 0.3f);
    glColor3f(1, 1, 1);
    gluCylinder(quadric(), 0.115, 0.09, 0.12, 8, 1);    /* the stripe */
    glPopMatrix();
}

static void lantern_wire(float z)
{
    glDisable(GL_LIGHTING);
    glColor3f(0.1f, 0.08f, 0.1f);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= 16; i++) {
        float s = i / 16.0f;
        glVertex3f(-AX + 2 * AX * s, 5.6f - 0.7f * 4 * s * (1 - s), z);
    }
    glEnd();
    for (int i = 1; i <= 5; i++) {
        float s = i / 6.0f, y = 5.6f - 0.7f * 4 * s * (1 - s) - 0.45f;
        glColor3f(1, 0.35f, 0.2f);
        glPushMatrix();
        glTranslatef(-AX + 2 * AX * s, y, z);
        glScalef(1, 1.25f, 1);
        gluSphere(quadric(), 0.22, 8, 6);
        glPopMatrix();
        glColor3f(0.15f, 0.1f, 0.05f);
        box(-AX + 2 * AX * s - 0.08f, y + 0.25f, z - 0.08f, -AX + 2 * AX * s + 0.08f, y + 0.34f,
            z + 0.08f, 1);
    }
    glEnable(GL_LIGHTING);
}

static void build_static(void)
{
    l_static = glGenLists(1);
    glNewList(l_static, GL_COMPILE);

    /* The ground, and its dashed line. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_asphalt);
    glColor3f(1, 1, 1);
    quad_grid(v3(-AX - 0.5f, 0, 8), v3(2 * AX + 1, 0, 0), v3(0, 0, -100), 9, 50,
              (2 * AX + 1) / 2.5f, 100 / 2.5f);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glColor3f(1, 0.85f, 0.2f);
    glNormal3f(0, 1, 0);
    glBegin(GL_QUADS);
    for (float z = 6; z > -70; z -= 3) {
        glVertex3f(-0.08f, 0, z);
        glVertex3f(0.08f, 0, z);
        glVertex3f(0.08f, 0, z - 1.5f);
        glVertex3f(-0.08f, 0, z - 1.5f);
    }
    glEnd();
    glDisable(GL_POLYGON_OFFSET_FILL);

    /* The walls. */
    facade(-1, 8, -9, -4.0f, 8, 1, 0.75f, 0.6f, t_plaster, 3);
    facade(-1, -9, -21, -4.3f, 10, 1, 1, 1, t_brick, 2);
    facade(-1, -21, -36, -4.0f, 7, 0.45f, 0.8f, 0.8f, t_plaster, 3);
    facade(-1, -36, -50, -4.2f, 9, 0.78f, 0.62f, 0.95f, t_plaster, 3);
    facade(-1, -50, -66, -4.0f, 8, 1, 1, 1, t_brick, 2);
    facade(-1, -66, -80, -4.1f, 11, 1, 0.85f, 0.45f, t_plaster, 3);
    facade(1, 8, -5, 4.0f, 7, 0.6f, 0.92f, 0.6f, t_plaster, 3);
    facade(1, -5, -19, 4.2f, 9, 1, 1, 1, t_brick, 2);
    facade(1, -19, -31, 4.0f, 8, 1, 0.62f, 0.72f, t_plaster, 3);
    facade(1, -31, -45, 4.3f, 6.5f, 0.55f, 0.72f, 1, t_plaster, 3);
    facade(1, -45, -60, 4.0f, 9, 1, 0.68f, 0.38f, t_plaster, 3);
    facade(1, -60, -80, 4.1f, 7, 1, 1, 1, t_brick, 2);

    shutter(-1, -4.0f, -3, 2.8f);
    shutter(1, 4.2f, -12, 3.0f);
    shutter(-1, -4.2f, -43, 2.8f);
    shutter(1, 4.0f, -52, 3.2f);
    shutter(-1, -4.1f, -72, 3.0f);
    graffiti(1, 4.0f, 0.6f, -25, 4.0f);
    graffiti(-1, -4.0f, 0.4f, -57, 3.6f);
    graffiti(1, 4.1f, 0.5f, -66, 3.2f);

    /* Air conditioners, pipes. */
    static const float acs[][4] = { { -1, -4.0f, 4.4f, -6 }, { 1, 4.2f, 5.6f, -9 },
                                    { -1, -4.3f, 6.8f, -15 }, { 1, 4.0f, 4.2f, -28 },
                                    { -1, -4.2f, 5.0f, -46 }, { 1, 4.0f, 6.2f, -58 } };
    for (unsigned i = 0; i < sizeof acs / sizeof acs[0]; i++) {
        glColor3f(0.85f, 0.85f, 0.82f);
        wall_box(acs[i][0], acs[i][1], acs[i][2], acs[i][3], 0.9f, 0.6f, 0.55f);
        glColor3f(0.25f, 0.25f, 0.28f);
        wall_box(acs[i][0], acs[i][1] + acs[i][0] * 0.56f, acs[i][2] + 0.08f, acs[i][3], 0.6f,
                 0.44f, 0.02f);
    }
    glColor3f(0.4f, 0.42f, 0.45f);
    static const float pipes[][2] = { { -3.9f, -8.5f }, { 3.9f, -18.5f }, { -3.9f, -35.5f },
                                      { 3.9f, -44.5f }, { -3.9f, -65.5f } };
    for (unsigned i = 0; i < sizeof pipes / sizeof pipes[0]; i++) {
        glPushMatrix();
        glTranslatef(pipes[i][0], 0, pipes[i][1]);
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), 0.09, 0.09, 7.5, 6, 1);
        glPopMatrix();
    }

    /* Props: a dumpster, crates, cones, barrels, a barrier, a vending machine. */
    glColor3f(0.25f, 0.6f, 0.35f);
    box(-3.9f, 0.1f, -14.4f, -2.6f, 1.3f, -12.0f, 1);
    glColor3f(0.18f, 0.45f, 0.26f);
    box(-3.95f, 1.3f, -14.5f, -2.55f, 1.4f, -11.9f, 1);
    crate(0, 0, -24, 1.0f);
    crate(1.1f, 0, -24.2f, 1.0f);
    crate(1.05f, 1.0f, -24.1f, 0.8f);
    crate(-3.2f, 0, -18.5f, 1.1f);
    cone(-1.6f, -29.0f);
    cone(-2.3f, -30.2f);
    cone(2.0f, -60.0f);
    cone(-2.4f, -61.5f);
    glColor3f(0.2f, 0.4f, 0.9f);
    for (int i = 0; i < 3; i++) {
        glPushMatrix();
        glTranslatef(3.3f - (i == 2) * 0.6f, 0, -29.6f - i * 0.75f);
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), 0.32, 0.32, 1.0, 10, 1);
        glTranslatef(0, 0, 1.0f);
        gluDisk(quadric(), 0, 0.32, 10, 1);
        glPopMatrix();
    }
    for (int i = 0; i < 6; i++) {                       /* the barrier */
        glColor3f(i & 1 ? 1 : 0.9f, i & 1 ? 1 : 0.15f, i & 1 ? 1 : 0.1f);
        box(-1.5f + i * 0.5f, 0.55f, -47.1f, -1.0f + i * 0.5f, 0.85f, -46.9f, 1);
    }
    glColor3f(0.3f, 0.3f, 0.3f);
    box(-1.45f, 0, -47.1f, -1.3f, 0.85f, -46.9f, 1);
    box(1.3f, 0, -47.1f, 1.45f, 0.85f, -46.9f, 1);
    glColor3f(0.9f, 0.9f, 0.95f);                       /* the vending machine */
    box(3.4f, 0, -38.7f, 4.3f, 2.0f, -37.3f, 1);
    glDisable(GL_LIGHTING);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glColor3f(0.6f, 0.95f, 1);
    glBegin(GL_QUADS);
    glVertex3f(3.39f, 0.9f, -37.45f); glVertex3f(3.39f, 0.9f, -38.4f);
    glVertex3f(3.39f, 1.9f, -38.4f);  glVertex3f(3.39f, 1.9f, -37.45f);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) {
            static const float pc[][3] = { { 1, 0.2f, 0.2f }, { 0.2f, 0.5f, 1 },
                                           { 1, 0.8f, 0.1f }, { 0.3f, 0.9f, 0.3f } };
            glColor3fv(pc[(r + c) % 4]);
            float y = 1.05f + r * 0.3f, z = -37.55f - c * 0.22f;
            glVertex3f(3.385f, y, z);         glVertex3f(3.385f, y, z - 0.14f);
            glVertex3f(3.385f, y + 0.2f, z - 0.14f); glVertex3f(3.385f, y + 0.2f, z);
        }
    glEnd();
    glDisable(GL_POLYGON_OFFSET_FILL);

    /* The lanterns across the alley. */
    glEnable(GL_LIGHTING);
    lantern_wire(-14);
    lantern_wire(-33);
    lantern_wire(-55);

    /* The fence at the end (alpha test), and the skyline beyond it. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_fence);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glDisable(GL_LIGHTING);
    glColor3f(0.75f, 0.72f, 0.75f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);  glVertex3f(-AX, 0, -76);
    glTexCoord2f(16, 0); glVertex3f(AX, 0, -76);
    glTexCoord2f(16, 6); glVertex3f(AX, 3, -76);
    glTexCoord2f(0, 6);  glVertex3f(-AX, 3, -76);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.35f, 0.35f, 0.38f);
    for (float x = -AX; x <= AX + 0.01f; x += 2) {
        glBegin(GL_QUADS);
        glVertex3f(x - 0.04f, 0, -75.98f); glVertex3f(x + 0.04f, 0, -75.98f);
        glVertex3f(x + 0.04f, 3.1f, -75.98f); glVertex3f(x - 0.04f, 3.1f, -75.98f);
        glEnd();
    }
    for (int i = 0; i < 14; i++) {
        float x = -26 + i * 4.0f + hashf(i) * 2, hgt = 10 + hashf(i + 50) * 22;
        float z = -100 - hashf(i + 9) * 25;
        glColor3f(0.32f, 0.2f, 0.42f);
        box(x - 2, 0, z - 3, x + 2, hgt, z + 3, 1);
    }
    glEnable(GL_LIGHTING);
    glEndList();
}

/* ---- the runner ------------------------------------------------------------- */

static float jump_height(float z)
{
    for (unsigned i = 0; i < sizeof jumps / sizeof jumps[0]; i++) {
        float d = (z - jumps[i]) / 1.7f;
        if (fabsf(d) < 1)
            return 1.35f * (1 - d * d);
    }
    return 0;
}

static float run_u(double t) { return clampf((float)((t - START) / RUN), 0, 1); }

static vec3 run_dir(float u)
{
    vec3 a = path_point(run_path, RUN_POINTS, clampf(u - 0.02f, 0, 1));
    vec3 b = path_point(run_path, RUN_POINTS, clampf(u + 0.02f, 0, 1));
    vec3 d = v3_sub(b, a);
    d.y = 0;
    return v3_norm(d);
}

static void limb(float x, float y, float z, float sx, float sy, float sz, float angle)
{
    /* A box hanging from (x,y,z), swung by angle about the x axis. */
    glPushMatrix();
    glTranslatef(x, y, z);
    glRotatef(angle, 1, 0, 0);
    box(-sx / 2, -sy, -sz / 2, sx / 2, 0, sz / 2, 1);
    glPopMatrix();
}

static void runner(double t, vec3 p, float yaw, float jump)
{
    float u = run_u(t);
    int running = u > 0 && u < 1, won = t > START + RUN;
    float phase = u * 120.0f;                   /* strides along the way */
    float swing = running ? 42 * sinf(phase) : 0;
    float bob = running ? 0.06f * fabsf(sinf(phase)) : 0;
    float arm_l = -swing * 0.8f, arm_r = swing * 0.8f, leg_l = swing, leg_r = -swing;
    if (jump > 0.05f) {
        leg_l = -60; leg_r = 30; arm_l = -150; arm_r = -20;
    }
    float lean = running ? -10 : 0;
    if (won) {                                  /* waving at the camera */
        float wave = sinf((float)(t - START - RUN) * 9);
        arm_l = 165 + 15 * wave;
        arm_r = 150 - 20 * wave;
        bob = 0.08f * fabsf(sinf((float)t * 5));
    }

    glPushMatrix();
    glTranslatef(p.x, p.y + jump + bob, p.z);
    glRotatef(yaw, 0, 1, 0);
    glRotatef(lean, 1, 0, 0);
    for (int side = -1; side <= 1; side += 2) {
        glPushMatrix();
        glTranslatef(side * 0.11f, 0.9f, 0);
        glRotatef(side < 0 ? leg_l : leg_r, 1, 0, 0);
        glColor3f(0.2f, 0.25f, 0.5f);           /* jeans */
        box(-0.085f, -0.8f, -0.1f, 0.085f, 0, 0.1f, 1);
        glColor3f(0.95f, 0.95f, 0.95f);         /* a shoe */
        box(-0.095f, -0.9f, -0.22f, 0.095f, -0.78f, 0.11f, 1);
        glPopMatrix();
    }
    glColor3f(0.85f, 0.15f, 0.2f);              /* the hoodie */
    box(-0.23f, 0.88f, -0.13f, 0.23f, 1.48f, 0.13f, 1);
    limb(-0.3f, 1.44f, 0, 0.13f, 0.58f, 0.15f, arm_l);
    limb(0.3f, 1.44f, 0, 0.13f, 0.58f, 0.15f, arm_r);
    glColor3f(1, 0.8f, 0.62f);                  /* the head */
    box(-0.13f, 1.5f, -0.13f, 0.13f, 1.78f, 0.13f, 1);
    glColor3f(0.15f, 0.1f, 0.08f);              /* hair */
    box(-0.14f, 1.7f, -0.14f, 0.14f, 1.82f, 0.14f, 1);
    box(-0.14f, 1.56f, 0.06f, 0.14f, 1.72f, 0.14f, 1);
    glColor3f(0.95f, 0.85f, 0.1f);              /* a cap */
    box(-0.145f, 1.78f, -0.145f, 0.145f, 1.86f, 0.145f, 1);
    box(-0.12f, 1.78f, -0.3f, 0.12f, 1.8f, -0.12f, 1);
    glPopMatrix();
}

/* ---- gems ------------------------------------------------------------------- */

static float gem_u(int k) { return 0.045f + k * 0.04f; }

static vec3 gem_at(int k)
{
    vec3 p = path_point(run_path, RUN_POINTS, gem_u(k));
    p.y = 1.0f + jump_height(p.z);
    return p;
}

static const float gem_col[3][3] = { { 0.3f, 1, 1 }, { 1, 0.3f, 0.9f }, { 1, 0.85f, 0.2f } };

static void gem(void)
{
    static const float v[6][3] = { { 0, 0.32f, 0 }, { 0, -0.32f, 0 }, { 0.2f, 0, 0 },
                                   { -0.2f, 0, 0 }, { 0, 0, 0.2f }, { 0, 0, -0.2f } };
    static const int f[8][3] = { { 0, 4, 2 }, { 0, 2, 5 }, { 0, 5, 3 }, { 0, 3, 4 },
                                 { 1, 2, 4 }, { 1, 5, 2 }, { 1, 3, 5 }, { 1, 4, 3 } };
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 8; i++) {
        vec3 a = v3(v[f[i][0]][0], v[f[i][0]][1], v[f[i][0]][2]);
        vec3 b = v3(v[f[i][1]][0], v[f[i][1]][1], v[f[i][1]][2]);
        vec3 c = v3(v[f[i][2]][0], v[f[i][2]][1], v[f[i][2]][2]);
        vec3 n = v3_norm(v3_cross(v3_sub(b, a), v3_sub(c, a)));
        glNormal3f(n.x, n.y, n.z);
        glVertex3fv(v[f[i][0]]);
        glVertex3fv(v[f[i][1]]);
        glVertex3fv(v[f[i][2]]);
    }
    glEnd();
}

static int gems_taken(double t)
{
    int n = 0;
    for (int k = 0; k < GEMS; k++)
        n += run_u(t) >= gem_u(k);
    return n;
}

static void gems(double t, vec3 right, vec3 up, int glow)
{
    float u = run_u(t);
    for (int k = 0; k < GEMS; k++) {
        vec3 p = gem_at(k);
        const float *c = gem_col[k % 3];
        if (u >= gem_u(k)) {                    /* taken: a burst of sparkles */
            float age = (float)(t - (START + gem_u(k) * RUN));
            if (!glow || age > 0.6f)
                continue;
            glPointSize(3);
            glColor4f(c[0], c[1], c[2], 1 - age / 0.6f);
            glBegin(GL_POINTS);
            for (int i = 0; i < 12; i++) {
                float a = i * 0.5236f, d = age * 2.4f;
                glVertex3f(p.x + d * cosf(a), p.y + d * sinf(a) * 0.8f + age, p.z);
            }
            glEnd();
            glPointSize(1);
            continue;
        }
        float bob = 0.12f * sinf((float)t * 3 + k);
        if (glow) {
            glColor4f(c[0], c[1], c[2], 0.5f);
            glBegin(GL_QUADS);
            billboard(v3(p.x, p.y + bob, p.z), right, up, 1.1f, 1.1f);
            glEnd();
            continue;
        }
        glColor3fv(c);
        glPushMatrix();
        glTranslatef(p.x, p.y + bob, p.z);
        glRotatef((float)t * 140 + k * 20, 0, 1, 0);
        gem();
        glPopMatrix();
    }
}

/* ---- the frame -------------------------------------------------------------- */

static void sky(int w, int h)
{
    ortho_begin(w, h);
    glBegin(GL_QUADS);
    glColor3f(0.22f, 0.12f, 0.42f);
    glVertex2f(0, 0);
    glVertex2f(w, 0);
    glColor3f(0.95f, 0.45f, 0.45f);
    glVertex2f(w, h * 0.45f);
    glVertex2f(0, h * 0.45f);
    glVertex2f(0, h * 0.45f);
    glVertex2f(w, h * 0.45f);
    glColor3f(1, 0.75f, 0.45f);
    glVertex2f(w, h * 0.65f);
    glVertex2f(0, h * 0.65f);
    glVertex2f(0, h * 0.65f);
    glVertex2f(w, h * 0.65f);
    glVertex2f(w, h);
    glVertex2f(0, h);
    glEnd();
    ortho_end();
}

static void lights(double t)
{
    GLfloat amb[4] = { 0.3f, 0.24f, 0.36f, 1 };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    light_point(GL_LIGHT0, v3(0.15f, 0.45f, -1), 0, 1.0f, 0.62f, 0.38f, 0, 0);    /* the sun */
    light_point(GL_LIGHT1, v3(-0.3f, 1, 0.4f), 0, 0.38f, 0.32f, 0.55f, 0, 0);     /* the sky */
    float buzz = hashf((unsigned)(t * 10)) < 0.08f ? 0.3f : 1;
    light_point(GL_LIGHT2, v3(-3.4f, 3.6f, -26), 1, 1.6f * buzz, 0.4f * buzz, 1.1f * buzz, 0.15f, 0.08f);
    light_point(GL_LIGHT3, v3(3.0f, 1.5f, -38), 1, 0.5f, 1.2f, 1.5f, 0.15f, 0.1f);
    light_point(GL_LIGHT4, v3(0, 4.8f, -55), 1, 1.6f, 0.6f, 0.3f, 0.1f, 0.05f);
    light_point(GL_LIGHT5, v3(0, 4.8f, -14), 1, 1.6f, 0.6f, 0.3f, 0.1f, 0.05f);
}

static void neon(double t, vec3 right, vec3 up, int glow)
{
    float buzz = hashf((unsigned)(t * 10)) < 0.08f ? 0.3f : 1;
    if (glow) {
        glColor4f(1, 0.3f, 0.8f, 0.45f * buzz);
        glBegin(GL_QUADS);
        billboard(v3(-3.6f, 3.9f, -26), right, up, 4.5f, 2.5f);
        glColor4f(0.3f, 0.9f, 1, 0.4f);
        billboard(v3(3.9f, 2.9f, -38), right, up, 2.8f, 1.6f);
        glColor4f(1, 0.4f, 0.2f, 0.35f);
        for (int w = 0; w < 3; w++) {
            float z = w == 0 ? -14 : w == 1 ? -33 : -55;
            for (int i = 1; i <= 5; i++) {
                float s = i / 6.0f;
                billboard(v3(-AX + 2 * AX * s, 5.6f - 2.8f * s * (1 - s) - 0.45f, z), right, up,
                          1.4f, 1.4f);
            }
        }
        glEnd();
        return;
    }
    glDisable(GL_LIGHTING);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -4);
    static const char cafe[] = "CAFE", h24[] = "24H";
    glColor3f(1, 0.35f + 0.4f * buzz, 0.9f);
    for (int i = 0; cafe[i]; i++) {
        glPushMatrix();
        glTranslatef(-3.98f, 4.4f, -24.4f - i * 0.95f);
        glRotatef(90, 0, 1, 0);
        glyph_quads(cafe[i], 0.14f);
        glPopMatrix();
    }
    glColor3f(0.5f, 1, 1);
    for (int i = 0; h24[i]; i++) {
        glPushMatrix();
        glTranslatef(3.98f, 3.2f, -37.2f + i * 0.55f - 0.5f);
        glRotatef(-90, 0, 1, 0);
        glyph_quads(h24[i], 0.08f);
        glPopMatrix();
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_LIGHTING);
}

static void hud_text(float x, float y, float px, const char *s, float r, float g, float b, float a)
{
    glColor4f(0.05f, 0.02f, 0.1f, a);
    text_blocks(x - px, y, px, s);
    text_blocks(x + px, y, px, s);
    text_blocks(x, y - px, px, s);
    text_blocks(x, y + px, px, s);
    glColor4f(r, g, b, a);
    text_blocks(x, y, px, s);
}

static void hud(double t, int w, int h, float px)
{
    char buf[32];
    float u = run_u(t);
    /* Life: five blocks. */
    hud_text(8 * px, 6 * px, px, "LIFE", 1, 1, 1, 1);
    for (int i = 0; i < 5; i++) {
        float x = 34 * px + i * 9 * px;
        rect(x - px, 5 * px, 9 * px, 9 * px, 0.05f, 0.02f, 0.1f, 1);
        rect(x, 6 * px, 7 * px, 7 * px, i < 4 ? 1 : 0.35f, 0.2f, 0.3f, 1);
        rect(x + px, 7 * px, 2 * px, 2 * px, 1, 0.8f, 0.85f, i < 4 ? 1 : 0.3f);
    }
    /* Gems. */
    snprintf(buf, sizeof buf, "x %02d", gems_taken(t));
    float gx = w - 50 * px;
    glColor4f(0.3f, 1, 1, 1);
    glBegin(GL_TRIANGLES);
    glVertex2f(gx, 9.5f * px); glVertex2f(gx + 4 * px, 4 * px); glVertex2f(gx + 8 * px, 9.5f * px);
    glColor4f(0.1f, 0.6f, 0.8f, 1);
    glVertex2f(gx, 9.5f * px); glVertex2f(gx + 8 * px, 9.5f * px); glVertex2f(gx + 4 * px, 15 * px);
    glEnd();
    hud_text(gx + 12 * px, 6 * px, px, buf, 1, 1, 0.5f, 1);
    /* Time. */
    int secs = (int)(t < START ? 0 : (t > START + RUN ? RUN : t - START));
    snprintf(buf, sizeof buf, "TIME %d:%02d", secs / 60, secs % 60);
    hud_text((w - text_width(buf, px)) / 2, 6 * px, px, buf, 1, 1, 1, 1);
    /* The way: start, the runner, the goal. */
    float bx = 10 * px, bw = 90 * px, by = h - 14 * px;
    rect(bx - px, by - px, bw + 2 * px, 4 * px, 0.05f, 0.02f, 0.1f, 0.8f);
    rect(bx, by, bw * u, 2 * px, 1, 0.85f, 0.2f, 1);
    rect(bx + bw * u - 2 * px, by - 2 * px, 4 * px, 6 * px, 1, 0.2f, 0.3f, 1);
    hud_text(bx + bw + 5 * px, by - 2 * px, px, "GOAL", 1, 1, 1, 1);
    /* Messages. */
    if (t > 4.3 && t < 5.5 && fmod(t, 0.3) < 0.2)
        hud_text((w - text_width("GO!", px * 4)) / 2, h * 0.3f, px * 4, "GO!", 1, 0.9f, 0.2f, 1);
    if (t > START + RUN + 0.3) {
        const char *s = "STAGE CLEAR!";
        float a = smooth01((float)(t - START - RUN - 0.3) * 3);
        hud_text((w - text_width(s, px * 3)) / 2, h * 0.14f, px * 3, s, 1, 0.9f, 0.2f, a);
        snprintf(buf, sizeof buf, "GEMS %d / %d", gems_taken(t), GEMS);
        hud_text((w - text_width(buf, px * 1.5f)) / 2, h * 0.14f + 30 * px, px * 1.5f, buf, 1,
                 1, 1, a);
    }
}

static void retro_init(void)
{
    t_plaster = make_plaster();
    t_brick = make_brick();
    t_shutter = make_shutter();
    t_asphalt = make_asphalt();
    t_crate = make_crate();
    t_graffiti = make_graffiti();
    t_fence = make_fence();
    t_soft = tex_soft();
    glGenTextures(1, &t_frame);
    glBindTexture(GL_TEXTURE_2D, t_frame);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 512, 256, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    build_static();
    last_t = -1;
}

static void retro_draw(double t, int w, int h)
{
    /* The low resolution: the window divided by a whole number, about 224
     * lines, in at most 512x256 (the texture). */
    int scale = (int)(h / 224.0 + 0.5);
    if (scale < 1)
        scale = 1;
    while ((w + scale - 1) / scale > 512 || (h + scale - 1) / scale > 256)
        scale++;
    int rw = (w + scale - 1) / scale, rh = (h + scale - 1) / scale;

    /* Where the runner is, and the camera behind it. */
    float u = run_u(t);
    vec3 p = path_point(run_path, RUN_POINTS, u), dir = run_dir(u);
    float jump = jump_height(p.z), yaw = atan2f(-dir.x, -dir.z) * 57.29578f;
    vec3 eye = v3(p.x - dir.x * 4.8f, 2.5f + jump * 0.3f, p.z - dir.z * 4.8f);
    vec3 at = v3(p.x + dir.x * 3, 1.2f + jump * 0.4f, p.z + dir.z * 3);
    double after = t - (START + RUN);
    if (after > 0) {                    /* the camera comes round to the front */
        float a = smooth01((float)after / 2.5f) * 3.3f, s = sinf(a), c = cosf(a);
        vec3 back = v3(-dir.x * 4.8f, 0, -dir.z * 4.8f);
        eye = v3(p.x + back.x * c - back.z * s, 2.5f - 0.9f * smooth01((float)after / 2.5f),
                 p.z + back.x * s + back.z * c);
        at = v3(p.x, 1.2f, p.z);
        yaw += smooth01((float)after / 1.5f) * 180;
    }

    glClearColor(1, 0.7f, 0.5f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(0, 0, rw, rh);
    sky(rw, rh);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(62, (double)rw / rh, 0.2, 200);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(eye.x, eye.y, eye.z, at.x, at.y, at.z, 0, 1, 0);
    vec3 right, up;
    camera_axes(&right, &up);

    /* The sun, beyond everything and the fog. */
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    glBegin(GL_QUADS);
    glColor4f(1, 0.9f, 0.5f, 1);
    billboard(v3(0, 14, -170), right, up, 24, 24);
    glColor4f(1, 0.6f, 0.3f, 0.6f);
    billboard(v3(0, 14, -170), right, up, 90, 90);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glColor3f(1, 0.95f, 0.75f);
    glPushMatrix();
    glTranslatef(0, 14, -170);
    gluSphere(quadric(), 6, 16, 10);
    glPopMatrix();
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);

    GLfloat fogc[4] = { 1, 0.62f, 0.48f, 1 };
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 20);
    glFogf(GL_FOG_END, 85);
    glFogfv(GL_FOG_COLOR, fogc);
    glEnable(GL_FOG);

    lights(t);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);
    glCallList(l_static);
    neon(t, right, up, 0);
    runner(t, p, yaw, jump);
    GLfloat spec[4] = { 1, 1, 1, 1 }, none[4] = { 0, 0, 0, 1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 30);
    glShadeModel(GL_FLAT);
    gems(t, right, up, 0);
    glShadeModel(GL_SMOOTH);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, none);
    glDisable(GL_LIGHTING);

    /* The blob shadow, then what glows. */
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -4);
    float sh = 0.9f - jump * 0.3f;
    glColor4f(0.1f, 0.0f, 0.15f, 0.55f - jump * 0.2f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(p.x - sh, 0, p.z + sh);
    glTexCoord2f(1, 0); glVertex3f(p.x + sh, 0, p.z + sh);
    glTexCoord2f(1, 1); glVertex3f(p.x + sh, 0, p.z - sh);
    glTexCoord2f(0, 1); glVertex3f(p.x - sh, 0, p.z - sh);
    glEnd();
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    neon(t, right, up, 1);
    gems(t, right, up, 1);
    /* The goal: a ring of light, turning. */
    float spin = (float)t * 2;
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 24; i++) {
        float a = i * 0.2618f + spin, c = cosf(a), s = sinf(a);
        glColor4f(1, 0.95f, 0.4f, 0.55f);
        glVertex3f(c * 1.1f, 0.02f, -71 + s * 1.1f);
        glColor4f(1, 0.6f, 0.2f, 0);
        glVertex3f(c * 1.1f, 3.5f, -71 + s * 1.1f);
    }
    glEnd();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_FOG);

    /* The last frame over this one, faintly, then this one into the
     * texture. */
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_frame);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    float tu = rw / 512.0f, tv = rh / 256.0f;
    if (last_t >= 0 && t > last_t && t - last_t < 0.2) {
        glColor4f(1, 1, 1, 0.3f);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0);   glVertex2f(0, 0);
        glTexCoord2f(tu, 0);  glVertex2f(1, 0);
        glTexCoord2f(tu, tv); glVertex2f(1, 1);
        glTexCoord2f(0, tv);  glVertex2f(0, 1);
        glEnd();
    }
    last_t = t;
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, rw, rh);

    /* The frame, made big: each of its pixels scale x scale on the screen. */
    glDisable(GL_BLEND);
    glViewport(0, 0, w, h);
    float sw = (float)rw * scale / w, shh = (float)rh * scale / h;
    glColor4f(1, 1, 1, 1);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);   glVertex2f(0, 1 - shh);
    glTexCoord2f(tu, 0);  glVertex2f(sw, 1 - shh);
    glTexCoord2f(tu, tv); glVertex2f(sw, 1);
    glTexCoord2f(0, tv);  glVertex2f(0, 1);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);

    ortho_begin(w, h);
    if (scale >= 2) {                   /* scanlines: every other row darker */
        static GLubyte rows[128];
        for (int i = 0; i < 32; i++)
            rows[i * 4] = rows[i * 4 + 1] = rows[i * 4 + 2] = rows[i * 4 + 3] = (i & 1) ? 0xFF : 0;
        glPolygonStipple(rows);
        glEnable(GL_POLYGON_STIPPLE);
        rect(0, 0, w, h, 0, 0, 0.05f, 0.22f);
        glDisable(GL_POLYGON_STIPPLE);
    }
    hud(t, w, h, (float)scale);
    ortho_end();
}

static void retro_done(void)
{
    GLuint tex[] = { t_plaster, t_brick, t_shutter, t_asphalt, t_crate, t_graffiti, t_fence,
                     t_soft, t_frame };
    glDeleteTextures(9, tex);
    glDeleteLists(l_static, 1);
}

const struct level level_retro = {
    "DUSK RUN", "A 128-BIT AFTERNOON",
    retro_init, retro_draw, retro_done,
};
