/*
 * noir.c - level 1, "Night Rain": a city alley at night, after the rain.
 * Sodium lamps light one wall orange, a fluorescent tube turns a shutter
 * teal, the rest is blue-black. The wet street mirrors every light in long
 * broken streaks, a drizzle still falls, steam rises from a manhole, and
 * at the far end a covered passage glows, a figure walking into its light.
 *
 * What it draws with:
 * - the wet street: the road goes into the stencil buffer, the scene is
 *   drawn mirrored (glScalef(1,-1,1), a clip plane at the ground) where the
 *   stencil is set, its lights stretched into streaks; then the road is
 *   blended over it, its texture's alpha saying how wet each spot is;
 * - spotlights (sodium lamps) with attenuation, point lights (the tube,
 *   the passage, a red sign), a dim blue sky; specular on the wet ground;
 * - fog (GL_EXP2) in the colour of the night, mipmapped brick, concrete,
 *   asphalt, paving and shutters, display lists for what does not move,
 *   glPolygonOffset for windows and the manhole;
 * - drizzle as blended lines brighter in the lamps' light, splashes as
 *   rings and points, steam as soft sprites;
 * - beams under the lamps and glows added (GL_ONE blending);
 * - film grain blended with GL_DST_COLOR, GL_SRC_COLOR (2 x src x dst),
 *   a vignette in vertex colours.
 */
#include "demo.h"

#include <math.h>

#define ALLEY_X   3.5f      /* the walls stand at x = -3.5 and 3.5 */
#define ROAD_X    2.6f      /* the road between the kerbs */
#define KERB      0.15f
#define LEFT_H    16.0f
#define RIGHT_H   11.0f
#define Z_NEAR    6.0f
#define Z_PASS    -52.0f    /* the covered passage starts */
#define Z_FAR     -72.0f    /* ... and opens onto a lit street */

static GLuint t_brick, t_concrete, t_road, t_paving, t_shutter, t_blinds, t_cloud, t_soft, t_grain;
static GLuint l_walls, l_road, l_props;

/* Sodium lamps: a post on the left, a wall lamp by the fire escape. */
static const vec3 lamp_a = { -1.55f, 5.4f, -26.0f };
static const vec3 lamp_c = { 2.75f, 5.4f, -38.0f };
static const vec3 tube = { 3.3f, 3.1f, -21.0f };         /* the fluorescent tube */
static const vec3 neon_at = { -3.2f, 3.6f, -40.0f };     /* a small red sign */
static const vec3 pass_light = { 0.0f, 4.9f, -60.0f };

static const vec3 cam_path[] = {
    { 0.3f, 1.6f, 4.0f }, { -0.4f, 1.6f, -5.0f }, { 0.5f, 1.6f, -13.0f },
    { -0.2f, 1.6f, -21.0f }, { 0.2f, 1.6f, -28.0f }, { -0.1f, 1.6f, -34.0f },
    { 0.0f, 1.6f, -38.0f },
};
#define CAM_POINTS ((int)(sizeof cam_path / sizeof cam_path[0]))

/* ---- textures ------------------------------------------------------------ */

static GLuint make_brick(void)
{
    struct img im = img_new(256, 256);
    for (int y = 0; y < 256; y++) {
        int row = y / 16, yin = y % 16;
        for (int x = 0; x < 256; x++) {
            int xs = (x + (row & 1) * 32) % 256, col = xs / 64, xin = xs % 64;
            int mortar = yin < 2 || xin < 3;
            float base = 0.5f + 0.18f * (hashf(row * 31 + col * 7 + 1) - 0.5f);
            float n = fbm(x / 16.0f, y / 16.0f, 4, 16, 3);
            float grime = fbm(x / 64.0f, y / 256.0f, 3, 4, 9);       /* streaks down */
            float v = mortar ? 0.3f + 0.08f * n : base + 0.15f * (n - 0.5f);
            v *= 0.6f + 0.6f * grime;
            if (mortar)
                img_set(&im, x, y, v, v * 0.95f, v * 0.9f, 1);
            else
                img_set(&im, x, y, v * 1.1f, v * 0.62f, v * 0.48f, 1);
        }
    }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_concrete(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float n = fbm(x / 16.0f, y / 16.0f, 5, 8, 51);
            float streak = fbm(x / 8.0f, y / 128.0f, 2, 16, 52);
            float v = (0.55f + 0.25f * (n - 0.5f)) * (0.7f + 0.4f * streak);
            if (y % 64 < 2)
                v *= 0.6f;                              /* joints between pours */
            img_set(&im, x, y, v, v, v * 0.97f, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_road(void)
{
    /* Wet asphalt: dark, speckled. Alpha is how dry: low in the puddles and
     * the wet streaks, so the reflection shows; never 1, everything is wet. */
    struct img im = img_new(256, 256);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            float n = fbm(x / 6.0f, y / 6.0f, 3, 43, 21);
            float speck = hashf(y * 256 + x + 5);
            float puddle = smooth01((fbm(x / 64.0f, y / 64.0f, 4, 4, 5) - 0.48f) / 0.08f);
            float patch = fbm(x / 24.0f, y / 24.0f, 3, 11, 6);
            float v = (0.26f + 0.1f * n + (speck > 0.92f ? 0.08f : 0)) * (1 - 0.45f * puddle);
            float a = 0.7f - 0.45f * puddle + 0.18f * (patch - 0.5f) + 0.12f * (speck - 0.5f);
            img_set(&im, x, y, v * 0.92f, v * 0.96f, v * 1.06f, clampf(a, 0.12f, 0.8f));
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_paving(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int joint = x % 64 < 2 || y % 64 < 2;
            float n = fbm(x / 8.0f, y / 8.0f, 3, 16, 61);
            float tone = 0.45f + 0.12f * hashf((x / 64) * 3 + (y / 64) * 7);
            float v = joint ? 0.12f : tone * (0.8f + 0.3f * n);
            img_set(&im, x, y, v, v * 0.98f, v * 0.95f, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_shutter(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float rib = (y % 4) == 0 ? 0.35f : (y % 4) == 1 ? 0.95f : 0.7f;
            float v = rib * (0.85f + 0.15f * fbm(x / 8.0f, y / 32.0f, 2, 8, 3));
            img_set(&im, x, y, v, v, v, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_blinds(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float v = (y % 8) < 5 ? 0.9f - 0.25f * (y % 8) / 5.0f : 0.35f;
            if (x < 3 || x > 60 || y < 3 || y > 60 || (x > 30 && x < 33))
                v = 0.12f;                          /* the frame and its bar */
            img_set(&im, x, y, v, v, v, 1);
        }
    return tex_from(&im, 0);
}

static GLuint make_cloud(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float n = fbm(x / 32.0f, y / 32.0f, 5, 4, 77);
            img_set(&im, x, y, 1, 1, 1, smooth01((n - 0.3f) / 0.45f));
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_grain(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float v = 0.5f + 0.1f * (hashf(y * 128 + x + 999) + hashf(x * 131 + y) - 1);
            img_set(&im, x, y, v, v, v, 1);
        }
    return tex_from(&im, TEX_NEAREST);
}

/* ---- what does not move: display lists ------------------------------------ */

static void wall_quad(float x, float facing, float y0, float y1, float z0, float z1, float ts)
{
    /* A textured strip of wall, tessellated for the lights, facing the lane. */
    float len = z0 - z1, hgt = y1 - y0;
    if (facing > 0)
        quad_grid(v3(x, y0, z0), v3(0, 0, -len), v3(0, hgt, 0), (int)len + 1, (int)hgt + 1, len / ts, hgt / ts);
    else
        quad_grid(v3(x, y0, z1), v3(0, 0, len), v3(0, hgt, 0), (int)len + 1, (int)hgt + 1, len / ts, hgt / ts);
}

static void window_at(float x, float y, float z, float facing, int lit, int grille)
{
    /* A window on the wall at x (facing +1: the left wall, looking +x). */
    float fx = x + facing * 0.06f;
    glColor3f(0.3f, 0.28f, 0.27f);
    if (facing > 0)
        box(x, y - 0.12f, z - 0.7f, fx, y + 1.7f, z + 0.7f, 1);
    else
        box(fx, y - 0.12f, z - 0.7f, x, y + 1.7f, z + 0.7f, 1);
    float gx = fx + facing * 0.005f;
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glNormal3f(facing, 0, 0);
    if (lit) {
        glDisable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, t_blinds);
        if (lit == 3)
            glColor3f(0.45f, 0.75f, 0.7f);          /* a cold screen-lit room */
        else
            glColor3f(0.95f, 0.62f + 0.1f * lit, 0.3f);
    } else {
        glColor3f(0.02f, 0.025f, 0.035f);
    }
    float z0 = z - 0.58f * facing, z1 = z + 0.58f * facing;
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(gx, y, z0);
    glTexCoord2f(1, 0); glVertex3f(gx, y, z1);
    glTexCoord2f(1, 1); glVertex3f(gx, y + 1.55f, z1);
    glTexCoord2f(0, 1); glVertex3f(gx, y + 1.55f, z0);
    glEnd();
    if (lit) {
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_LIGHTING);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    if (grille) {                                   /* iron bars, a hand's width out */
        float bx = fx + facing * 0.12f;
        glDisable(GL_LIGHTING);
        glColor3f(0.03f, 0.03f, 0.035f);
        glBegin(GL_LINES);
        for (float zz = -0.6f; zz <= 0.61f; zz += 0.15f) {
            glVertex3f(bx, y - 0.05f, z + zz);
            glVertex3f(bx, y + 1.62f, z + zz);
        }
        for (float yy = 0.0f; yy <= 1.6f; yy += 0.4f) {
            glVertex3f(bx, y + yy, z - 0.62f);
            glVertex3f(bx, y + yy, z + 0.62f);
        }
        glEnd();
        glEnable(GL_LIGHTING);
    }
}

static void shutter(float side, float z, float w, float h)
{
    float x = side * (ALLEY_X - 0.02f);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_shutter);
    glColor3f(0.75f, 0.78f, 0.8f);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    float za = side < 0 ? z + w / 2 : z - w / 2, zb = side < 0 ? z - w / 2 : z + w / 2;
    glNormal3f(-side, 0, 0);
    for (int k = 0; k < 6; k++) {                   /* in rows, for the lights */
        float y0 = KERB + (h - KERB) * k / 6, y1 = KERB + (h - KERB) * (k + 1) / 6;
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 6; i++) {
            float zz = za + (zb - za) * i / 6;
            glTexCoord2f(i / 6.0f, y0 * 1.5f); glVertex3f(x, y0, zz);
            glTexCoord2f(i / 6.0f, y1 * 1.5f); glVertex3f(x, y1, zz);
        }
        glEnd();
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.18f, 0.18f, 0.2f);                  /* its box */
    box(side < 0 ? -ALLEY_X : ALLEY_X - 0.35f, h, z - w / 2 - 0.1f,
        side < 0 ? -ALLEY_X + 0.35f : ALLEY_X, h + 0.45f, z + w / 2 + 0.1f, 1);
}

static void ac_unit(float side, float y, float z)
{
    float x0 = side < 0 ? -ALLEY_X : ALLEY_X - 0.5f, x1 = side < 0 ? -ALLEY_X + 0.5f : ALLEY_X;
    glColor3f(0.55f, 0.56f, 0.55f);
    box(x0, y, z - 0.45f, x1, y + 0.55f, z + 0.45f, 1);
    glColor3f(0.12f, 0.12f, 0.13f);
    float gx = side < 0 ? x1 + 0.005f : x0 - 0.005f;
    box(side < 0 ? x1 - 0.01f : gx, y + 0.08f, z - 0.3f, side < 0 ? gx : x0 + 0.01f, y + 0.47f, z + 0.3f, 1);
}

static void build_walls(void)
{
    l_walls = glGenLists(1);
    glNewList(l_walls, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    /* Left: brick all the way up. Right: concrete below, brick above. */
    glBindTexture(GL_TEXTURE_2D, t_brick);
    glColor3f(0.85f, 0.8f, 0.78f);
    wall_quad(-ALLEY_X, 1, 0, LEFT_H, Z_NEAR, Z_PASS, 2.5f);
    wall_quad(ALLEY_X, -1, 3.0f, RIGHT_H, Z_NEAR, Z_PASS, 2.5f);
    glBindTexture(GL_TEXTURE_2D, t_concrete);
    glColor3f(0.7f, 0.75f, 0.75f);
    wall_quad(ALLEY_X, -1, 0, 3.0f, Z_NEAR, Z_PASS, 3.0f);
    /* The passage: walls, ceiling, and the building on top of it. */
    glColor3f(0.6f, 0.6f, 0.62f);
    wall_quad(-ALLEY_X, 1, 0, 5.2f, Z_PASS, Z_FAR, 3.0f);
    wall_quad(ALLEY_X, -1, 0, 5.2f, Z_PASS, Z_FAR, 3.0f);
    glNormal3f(0, -1, 0);
    quad_grid(v3(-ALLEY_X, 5.2f, Z_FAR), v3(2 * ALLEY_X, 0, 0), v3(0, 0, Z_PASS - Z_FAR), 7, 20, 2, 6);
    glBindTexture(GL_TEXTURE_2D, t_brick);
    glColor3f(0.75f, 0.72f, 0.7f);
    quad_grid(v3(-ALLEY_X, 5.2f, Z_PASS), v3(2 * ALLEY_X, 0, 0), v3(0, 8, 0), 7, 8, 2.8f, 3.2f);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.35f, 0.3f, 0.28f);                  /* a beam over the passage mouth */
    box(-ALLEY_X, 4.9f, Z_PASS, ALLEY_X, 5.5f, Z_PASS + 0.4f, 1);
    /* The tall building past the passage, its windows lit here and there. */
    glColor3f(0.2f, 0.17f, 0.16f);
    box(-12, 13, Z_FAR - 14, 12, 34, Z_FAR - 12, 1);
    glDisable(GL_LIGHTING);
    glBegin(GL_QUADS);
    for (int r = 0; r < 9; r++)
        for (int c = 0; c < 10; c++) {
            unsigned hs = hash32(r * 10 + c + 77);
            if ((hs & 3) == 0)
                continue;
            float lit = (hs & 7) < 3;
            float x = -10.5f + c * 2.3f, y = 14.5f + r * 2.2f, z = Z_FAR - 11.98f;
            if (lit)
                glColor3f(0.9f, 0.62f, 0.3f);
            else
                glColor3f(0.05f, 0.05f, 0.07f);
            glVertex3f(x, y, z); glVertex3f(x + 1, y, z);
            glVertex3f(x + 1, y + 1.3f, z); glVertex3f(x, y + 1.3f, z);
        }
    glEnd();
    /* The street beyond the passage, bright. */
    glBegin(GL_QUADS);
    glColor3f(0.65f, 0.55f, 0.45f);
    glVertex3f(-ALLEY_X, 0, Z_FAR); glVertex3f(ALLEY_X, 0, Z_FAR);
    glColor3f(0.35f, 0.3f, 0.3f);
    glVertex3f(ALLEY_X, 5.2f, Z_FAR); glVertex3f(-ALLEY_X, 5.2f, Z_FAR);
    glEnd();
    glEnable(GL_LIGHTING);

    /* Cornices against the sky. */
    glColor3f(0.2f, 0.18f, 0.17f);
    box(-ALLEY_X - 0.2f, LEFT_H, Z_PASS, -ALLEY_X + 0.35f, LEFT_H + 0.4f, Z_NEAR, 1);
    box(ALLEY_X - 0.35f, RIGHT_H, Z_PASS, ALLEY_X + 0.2f, RIGHT_H + 0.4f, Z_NEAR, 1);

    /* Windows: few lit, low ones barred; air conditioners under some. */
    for (int i = 0; i < 11; i++) {
        float z = 1.5f - i * 5.0f;
        for (int r = 0; r < 4; r++) {
            unsigned hsh = hash32(i * 7 + r * 131 + 5);
            int lit = (hsh & 7) < 2 ? 1 + (int)(hsh >> 8) % 3 : 0;
            window_at(-ALLEY_X, 2.6f + r * 3.3f, z, 1, lit, r == 0);
            if (r < 2 && (hsh >> 12) % 3 == 0)
                ac_unit(-1, 2.6f + r * 3.3f - 0.7f, z + 1.2f);
            if (r < 2 && i % 4 != 1) {
                hsh = hash32(i * 11 + r * 71 + 9);
                lit = (hsh & 7) < 2 ? 1 + (int)(hsh >> 8) % 3 : 0;
                window_at(ALLEY_X, 4.2f + r * 3.3f, z - 2.5f, -1, lit, 0);
            }
        }
    }
    shutter(1, -21.0f, 3.2f, 2.7f);
    shutter(-1, -4.0f, 2.6f, 2.5f);
    shutter(1, -45.0f, 2.8f, 2.6f);
    glColor3f(0.25f, 0.2f, 0.17f);                  /* a door */
    box(ALLEY_X - 0.06f, KERB, -9.6f, ALLEY_X, 2.4f, -8.4f, 1);

    /* Drainpipes. */
    static const float pipes[][2] = { { -1, -2 }, { -1, -27 }, { -1, -47 },
                                      { 1, -17 }, { 1, -38 } };
    glColor3f(0.2f, 0.2f, 0.21f);
    for (unsigned i = 0; i < sizeof pipes / sizeof pipes[0]; i++) {
        float side = pipes[i][0], top = side < 0 ? LEFT_H : RIGHT_H;
        glPushMatrix();
        glTranslatef(side * (ALLEY_X - 0.1f), 0, pipes[i][1]);
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), 0.07, 0.07, top, 8, 1);
        glPopMatrix();
    }
    glEndList();
}

static void build_road(void)
{
    /* Its geometry only: drawn into the stencil buffer, then textured. */
    l_road = glGenLists(1);
    glNewList(l_road, GL_COMPILE);
    float len = Z_NEAR - Z_FAR;
    quad_grid(v3(-ROAD_X, 0, Z_NEAR), v3(2 * ROAD_X, 0, 0), v3(0, 0, -len),
              10, (int)(len * 2), 2 * ROAD_X / 6, len / 6);
    glEndList();
}

static void fire_escape(float side, float z0, float z1)
{
    float wall = side * ALLEY_X, edge = side * (ALLEY_X - 1.1f);
    float lo = wall < edge ? wall : edge, hi = wall < edge ? edge : wall;
    for (int lv = 0; lv < 3; lv++) {
        float y = 3.8f + lv * 2.8f;
        glColor3f(0.2f, 0.17f, 0.15f);
        box(lo, y - 0.06f, z0, hi, y, z1, 1);
        glDisable(GL_LIGHTING);
        glColor3f(0.06f, 0.05f, 0.05f);
        glBegin(GL_LINES);
        for (float z = z0; z <= z1 + 0.01f; z += 0.5f) {
            glVertex3f(edge, y, z);
            glVertex3f(edge, y + 1.0f, z);
        }
        glVertex3f(edge, y + 1.0f, z0); glVertex3f(edge, y + 1.0f, z1);
        glVertex3f(edge, y + 0.5f, z0); glVertex3f(edge, y + 0.5f, z1);
        glVertex3f(edge, y + 1.0f, z0); glVertex3f(wall, y + 1.0f, z0);
        glVertex3f(edge, y + 1.0f, z1); glVertex3f(wall, y + 1.0f, z1);
        if (lv < 2) {
            float sx = (wall + edge) / 2;
            for (int k = 0; k <= 12; k++) {
                float f = k / 12.0f, yy = y + f * 2.8f, zz = z0 + 0.4f + f * (z1 - z0 - 0.8f);
                glVertex3f(sx - side * 0.3f, yy, zz);
                glVertex3f(sx + side * 0.3f, yy, zz);
            }
            glVertex3f(sx - side * 0.32f, y, z0 + 0.4f);
            glVertex3f(sx - side * 0.32f, y + 2.8f, z1 - 0.4f);
            glVertex3f(sx + side * 0.32f, y, z0 + 0.4f);
            glVertex3f(sx + side * 0.32f, y + 2.8f, z1 - 0.4f);
        }
        if (lv == 0) {
            float lz = z1 - 0.3f;
            glVertex3f(edge, 1.4f, lz - 0.2f); glVertex3f(edge, y, lz - 0.2f);
            glVertex3f(edge, 1.4f, lz + 0.2f); glVertex3f(edge, y, lz + 0.2f);
            for (float yy = 1.6f; yy < y; yy += 0.35f) {
                glVertex3f(edge, yy, lz - 0.2f);
                glVertex3f(edge, yy, lz + 0.2f);
            }
        }
        glEnd();
        glEnable(GL_LIGHTING);
    }
}

static void cable(vec3 a, vec3 b, float sag)
{
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= 16; i++) {
        float s = i / 16.0f;
        glVertex3f(a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s - sag * 4 * s * (1 - s),
                   a.z + (b.z - a.z) * s);
    }
    glEnd();
}

static void build_props(void)
{
    l_props = glGenLists(1);
    glNewList(l_props, GL_COMPILE);
    GLfloat shiny[4] = { 0.6f, 0.6f, 0.6f, 1 }, dull[4] = { 0, 0, 0, 1 };

    /* Pavements: flagstones, kerbs. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_paving);
    glColor3f(0.8f, 0.8f, 0.82f);
    float len = Z_NEAR - Z_FAR, pw = ALLEY_X - ROAD_X;
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, shiny);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 40);
    quad_grid(v3(-ALLEY_X, KERB, Z_NEAR), v3(pw, 0, 0), v3(0, 0, -len), 1, (int)len, pw / 2, len / 2);
    quad_grid(v3(ROAD_X, KERB, Z_NEAR), v3(pw, 0, 0), v3(0, 0, -len), 1, (int)len, pw / 2, len / 2);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, dull);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.42f, 0.4f, 0.4f);
    box(-ROAD_X - 0.12f, 0, Z_FAR, -ROAD_X, KERB + 0.005f, Z_NEAR, 1);
    box(ROAD_X, 0, Z_FAR, ROAD_X + 0.12f, KERB + 0.005f, Z_NEAR, 1);

    /* The lamp post: a pole, an arm, a sodium head; a small cold light lower. */
    glColor3f(0.08f, 0.08f, 0.09f);
    glPushMatrix();
    glTranslatef(-ALLEY_X + 0.35f, KERB, lamp_a.z);
    glRotatef(-90, 1, 0, 0);
    gluCylinder(quadric(), 0.09, 0.06, lamp_a.y + 0.35f, 8, 1);
    glPopMatrix();
    box(-ALLEY_X + 0.35f, lamp_a.y + 0.3f, lamp_a.z - 0.04f, lamp_a.x + 0.1f, lamp_a.y + 0.38f, lamp_a.z + 0.04f, 1);
    glPushMatrix();
    glTranslatef(lamp_a.x, lamp_a.y + 0.32f, lamp_a.z);
    glRotatef(90, 1, 0, 0);
    gluCylinder(quadric(), 0.08, 0.3, 0.22, 12, 1);
    glPopMatrix();
    box(-ALLEY_X + 0.35f, 4.3f, lamp_a.z - 0.03f, -ALLEY_X + 0.75f, 4.36f, lamp_a.z + 0.03f, 1);
    /* The wall lamp by the fire escape. */
    box(lamp_c.x, lamp_c.y + 0.3f, lamp_c.z - 0.04f, ALLEY_X, lamp_c.y + 0.36f, lamp_c.z + 0.04f, 1);
    glPushMatrix();
    glTranslatef(lamp_c.x, lamp_c.y + 0.32f, lamp_c.z);
    glRotatef(90, 1, 0, 0);
    gluCylinder(quadric(), 0.06, 0.28, 0.22, 12, 1);
    glPopMatrix();
    /* The tube's housing over the shutter. */
    glColor3f(0.3f, 0.3f, 0.3f);
    box(tube.x - 0.1f, tube.y + 0.05f, tube.z - 1.0f, ALLEY_X, tube.y + 0.15f, tube.z + 1.0f, 1);

    /* Bags, crates and a pile of boards by the left wall. */
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, shiny);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 60);
    static const float bags[][4] = { { -2.95f, 0.45f, -24.2f, 0.4f }, { -2.85f, 0.4f, -25.0f, 0.34f },
                                     { 3.0f, 0.42f, -27.5f, 0.38f }, { 2.9f, 0.38f, -28.2f, 0.3f } };
    glColor3f(0.04f, 0.04f, 0.05f);
    for (unsigned i = 0; i < sizeof bags / sizeof bags[0]; i++) {
        glPushMatrix();
        glTranslatef(bags[i][0], bags[i][1], bags[i][2]);
        glScalef(1, 0.75f, 1);
        gluSphere(quadric(), bags[i][3], 12, 8);
        glPopMatrix();
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, dull);
    glColor3f(0.45f, 0.36f, 0.25f);
    for (int k = 0; k < 6; k++) {
        glPushMatrix();
        glTranslatef(-2.9f, KERB + 0.1f + k * 0.05f, -31.0f);
        glRotatef(25 + k * 9, 0, 1, 0);
        glRotatef(8 * (k & 1 ? 1 : -1), 0, 0, 1);
        box(-0.12f, 0, -1.2f, 0.12f, 0.05f, 1.2f, 1);
        glPopMatrix();
    }
    glColor3f(0.3f, 0.26f, 0.22f);
    box(2.75f, KERB, -50.0f, 3.4f, KERB + 0.8f, -49.1f, 1);
    box(2.8f, KERB + 0.8f, -49.9f, 3.35f, KERB + 1.4f, -49.3f, 1);

    /* The manhole the steam comes from. */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -2);
    glColor3f(0.07f, 0.07f, 0.08f);
    glPushMatrix();
    glTranslatef(0.6f, 0.005f, -24.0f);
    glRotatef(-90, 1, 0, 0);
    gluDisk(quadric(), 0, 0.42, 20, 1);
    glPopMatrix();
    glDisable(GL_POLYGON_OFFSET_FILL);

    fire_escape(1, -42.0f, -34.5f);

    /* Ceiling lights in the passage, and a red sign. */
    glDisable(GL_LIGHTING);
    glColor3f(1, 0.95f, 0.85f);
    for (int i = 0; i < 6; i++) {
        float z = Z_PASS - 2 - i * 3.2f;
        box(-0.4f, 5.12f, z - 0.15f, 0.4f, 5.2f, z + 0.15f, 1);
    }
    glColor3f(0.02f, 0.02f, 0.025f);                 /* cables against the sky */
    cable(v3(-ALLEY_X, 9.5f, -6), v3(ALLEY_X, 8.8f, -7), 0.8f);
    cable(v3(-ALLEY_X, 10.2f, -19), v3(ALLEY_X, 9.6f, -18), 0.6f);
    cable(v3(-ALLEY_X, 8.8f, -26), v3(ALLEY_X, 9.6f, -27), 1.0f);
    cable(v3(-ALLEY_X, 10.5f, -44), v3(ALLEY_X, 9.9f, -43), 0.7f);
    glEnable(GL_LIGHTING);
    glEndList();
}

/* ---- what moves ------------------------------------------------------------ */

static float tube_at(double t)
{
    /* A tired fluorescent tube: on, with a flicker now and then. */
    int tick = (int)(t * 20);
    if (t > 7.0 && t < 7.6)
        return (tick & 1) ? 0.25f : 1;
    return hashf(tick * 13 + 1) < 0.03f ? 0.4f : 1;
}

static void lights(float tube_on)
{
    GLfloat la[4] = { 0.08f, 0.09f, 0.13f, 1 };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, la);
    light_point(GL_LIGHT0, v3(-0.2f, 1, 0.3f), 0, 0.12f, 0.16f, 0.28f, 0, 0);       /* the sky */
    light_point(GL_LIGHT1, lamp_a, 1, 2.6f, 1.45f, 0.55f, 0.0f, 0.02f);           /* sodium */
    light_spot(GL_LIGHT1, v3(0.1f, -1, 0), 55, 3);
    light_point(GL_LIGHT2, lamp_c, 1, 2.6f, 1.45f, 0.55f, 0.0f, 0.02f);
    light_spot(GL_LIGHT2, v3(-0.35f, -1, 0), 60, 3);
    light_point(GL_LIGHT3, tube, 1, 0.5f * tube_on, 1.7f * tube_on, 1.35f * tube_on, 0.1f, 0.1f);
    light_point(GL_LIGHT4, pass_light, 1, 1.3f, 1.2f, 1.05f, 0.04f, 0.03f);
    light_point(GL_LIGHT5, neon_at, 1, 1.0f, 0.1f, 0.12f, 0.3f, 0.3f);
}

static void neon_sign(vec3 right, vec3 up, int glow)
{
    /* A small red sign over a door: "BAR", flat on the left wall. */
    static const char word[] = "BAR";
    if (glow) {
        glColor4f(1, 0.12f, 0.1f, 0.35f);
        glBegin(GL_QUADS);
        billboard(v3(neon_at.x + 0.15f, neon_at.y, neon_at.z), right, up, 2.4f, 1.4f);
        glEnd();
        return;
    }
    glColor3f(0.08f, 0.06f, 0.06f);
    box(-ALLEY_X, neon_at.y - 0.4f, neon_at.z - 0.95f, -ALLEY_X + 0.08f, neon_at.y + 0.4f, neon_at.z + 0.95f, 1);
    glDisable(GL_LIGHTING);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1, -4);
    glColor3f(1, 0.15f, 0.12f);
    for (int i = 0; word[i]; i++) {
        glPushMatrix();
        glTranslatef(-ALLEY_X + 0.085f, neon_at.y + 0.28f, neon_at.z + 0.75f - i * 0.6f);
        glRotatef(90, 0, 1, 0);
        glyph_quads(word[i], 0.08f);
        glPopMatrix();
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_LIGHTING);
}

static vec3 walker_at(double t)
{
    /* Far ahead, walking slowly into the passage's light. */
    return v3(-0.3f, 0, -54.0f - (float)t * 0.22f);
}

static void walker(double t)
{
    vec3 p = walker_at(t);
    float swing = 22 * sinf((float)t * 4.2f);
    glColor3f(0.02f, 0.02f, 0.025f);
    glPushMatrix();
    glTranslatef(p.x, 0, p.z);
    for (int s = -1; s <= 1; s += 2) {              /* legs */
        glPushMatrix();
        glTranslatef(s * 0.1f, 0.85f, 0);
        glRotatef(s * swing, 1, 0, 0);
        box(-0.065f, -0.85f, -0.07f, 0.065f, 0, 0.07f, 1);
        glPopMatrix();
    }
    glRotatef(-90, 1, 0, 0);
    glTranslatef(0, 0, 0.8f);
    gluCylinder(quadric(), 0.22, 0.19, 0.68, 10, 1);       /* a coat */
    glTranslatef(0, 0, 0.78f);
    gluSphere(quadric(), 0.11, 10, 6);
    glTranslatef(0.15f, 0, -0.05f);                         /* an umbrella */
    gluCylinder(quadric(), 0.012, 0.012, 0.55, 4, 1);
    glTranslatef(0, 0, 0.55f);
    gluCylinder(quadric(), 0.55, 0.0, 0.2, 12, 1);
    glPopMatrix();
}

/* The scene that the wet street shows too. */
static void scene(double t, float tube_on, vec3 right, vec3 up, float stretch)
{
    lights(tube_on);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);
    glCallList(l_walls);
    glCallList(l_props);
    neon_sign(right, up, 0);
    walker(t);
    glDisable(GL_LIGHTING);

    /* Unlit: the bulbs and the tube, then everything that glows, added
     * and unfogged (their light reaches through the night). */
    glColor3f(1, 0.75f, 0.4f);
    const vec3 *lamps[] = { &lamp_a, &lamp_c };
    for (int i = 0; i < 2; i++) {
        glPushMatrix();
        glTranslatef(lamps[i]->x, lamps[i]->y + 0.13f, lamps[i]->z);
        gluSphere(quadric(), 0.1, 8, 6);
        glPopMatrix();
    }
    glColor3f(0.6f * tube_on + 0.2f, 1 * tube_on + 0.1f, 0.9f * tube_on + 0.1f);
    box(tube.x - 0.08f, tube.y, tube.z - 0.9f, tube.x, tube.y + 0.05f, tube.z + 0.9f, 1);

    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    vec3 su = v3_scale(up, stretch);
    glBegin(GL_QUADS);
    for (int i = 0; i < 2; i++) {
        vec3 c = v3(lamps[i]->x, lamps[i]->y + 0.1f, lamps[i]->z);
        glColor4f(1, 0.7f, 0.35f, 0.95f);
        billboard(c, right, su, 1.6f, 1.6f);
        glColor4f(1, 0.6f, 0.25f, 0.25f);
        billboard(c, right, su, 7.0f, 7.0f);
    }
    glColor4f(1, 1, 1, 0.8f);                       /* the small cold light on the post */
    billboard(v3(-ALLEY_X + 0.8f, 4.3f, lamp_a.z), right, su, 0.7f, 0.7f);
    glColor4f(0.35f, 1, 0.8f, 0.5f * tube_on);
    billboard(v3(tube.x - 0.3f, tube.y, tube.z), right, su, 3.0f, 1.6f);
    for (int i = 0; i < 6; i++) {                   /* the passage lights */
        float z = Z_PASS - 2 - i * 3.2f;
        glColor4f(1, 0.92f, 0.8f, 0.7f);
        billboard(v3(0, 5.05f, z), right, su, 1.6f, 1.0f);
    }
    glColor4f(1, 0.85f, 0.65f, 0.35f);              /* the street beyond */
    billboard(v3(0, 2.2f, Z_FAR + 0.5f), right, su, 9, 6);
    glEnd();
    neon_sign(right, su, 1);
    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glEnable(GL_FOG);
}

static void beams(void)
{
    /* The light under each sodium lamp, as a cone added to the picture. */
    const vec3 *lamps[] = { &lamp_a, &lamp_c };
    const float lean[] = { 0.2f, -0.8f };
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (int i = 0; i < 2; i++) {
        vec3 l = *lamps[i];
        glBegin(GL_QUAD_STRIP);
        for (int k = 0; k <= 24; k++) {
            float a = k * 6.2831853f / 24, c = cosf(a), s = sinf(a);
            glColor4f(1, 0.65f, 0.3f, 0.06f);
            glVertex3f(l.x + 0.28f * c, l.y, l.z + 0.28f * s);
            glColor4f(1, 0.6f, 0.25f, 0.0f);
            glVertex3f(l.x + lean[i] + 2.6f * c, 0.02f, l.z + 2.6f * s);
        }
        glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

static float lamp_light(float x, float y, float z)
{
    /* How much the sodium lamps light a point: for the rain and steam. */
    const vec3 *lamps[] = { &lamp_a, &lamp_c };
    float best = 0;
    for (int i = 0; i < 2; i++) {
        float dx = x - lamps[i]->x * 0.85f, dz = z - lamps[i]->z;
        float r = sqrtf(dx * dx + dz * dz), reach = 0.6f + (lamps[i]->y - y) * 0.6f;
        if (y < lamps[i]->y + 0.3f && r < reach) {
            float v = 1 - r / reach;
            if (v > best)
                best = v;
        }
    }
    return best;
}

static void drizzle(double t, vec3 eye)
{
    const int drops = 420;
    const float top = 14, span = 28;
    glBegin(GL_LINES);
    for (int i = 0; i < drops; i++) {
        float speed = 9.0f + 2.5f * hashf(i * 5 + 4);
        float x = hashf(i * 5) * 6.8f - 3.4f;
        float y = top - fmodf(top * (1 - hashf(i * 5 + 1)) + speed * (float)t, top);
        float zi = -hashf(i * 5 + 2) * span;
        float zmin = eye.z - span + 2;
        float z = zmin + fmodf(fmodf(zi - zmin, span) + span, span);
        x -= 0.06f * (top - y);
        float lit = lamp_light(x, y, z), len = speed * 0.04f;
        /* Grey-blue in the dark, orange in the lamps' light. */
        glColor4f(0.6f + 0.4f * lit, 0.65f + 0.1f * lit, 0.8f - 0.45f * lit, 0);
        glVertex3f(x + 0.06f * len, y + len, z);
        glColor4f(0.6f + 0.4f * lit, 0.65f + 0.1f * lit, 0.8f - 0.45f * lit, 0.12f + 0.7f * lit);
        glVertex3f(x, y, z);
    }
    glEnd();

    /* Splashes in the puddles. */
    for (int i = 0; i < 50; i++) {
        float period = 0.4f + 0.35f * hashf(i * 3 + 50);
        float ph = (float)t / period + hashf(i * 3 + 51);
        int cyc = (int)floorf(ph);
        float age = ph - cyc;
        unsigned hsh = (unsigned)(i * 7919 + cyc * 104729);
        float x = hashf(hsh) * 5.0f - 2.5f, z = eye.z + 1 - hashf(hsh + 1) * 14;
        float lit = 0.3f + 0.7f * lamp_light(x, 0, z);
        float r = 0.03f + age * 0.18f, a = (1 - age) * 0.45f * lit;
        glColor4f(0.9f, 0.75f, 0.6f, a);
        glBegin(GL_LINE_LOOP);
        for (int k = 0; k < 10; k++) {
            float an = k * 0.6283185f;
            glVertex3f(x + r * cosf(an), 0.01f, z + r * 0.8f * sinf(an));
        }
        glEnd();
    }
}

static void steam(double t, vec3 right, vec3 up)
{
    glBegin(GL_QUADS);
    for (int i = 0; i < 20; i++) {
        float age = fmodf((float)t * 0.25f + i / 20.0f, 1);
        float x = 0.6f + age * 0.8f + 0.25f * sinf((float)t * 0.7f + i);
        float y = 0.2f + age * 4.5f, z = -24.0f + 0.3f * sinf(i * 2.1f);
        float size = 0.6f + age * 2.6f;
        float lit = 0.3f + 0.7f * lamp_light(x, y, z);
        glColor4f(0.75f + 0.25f * lit, 0.7f + 0.05f * lit, 0.75f - 0.3f * lit,
                  0.2f * smooth01(age * 6) * (1 - age) * lit);
        billboard(v3(x, y, z), right, up, size, size);
    }
    glEnd();
}

static void sky(double t)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_cloud);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glTranslatef((float)t * 0.01f, (float)t * 0.003f, 0);      /* the clouds drift */
    glMatrixMode(GL_MODELVIEW);
    glColor4f(0.22f, 0.3f, 0.48f, 0.9f);             /* lit from below by the city */
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(-30, 20, 30);
    glTexCoord2f(3, 0); glVertex3f(30, 20, 30);
    glTexCoord2f(3, 6); glVertex3f(30, 20, -120);
    glTexCoord2f(0, 6); glVertex3f(-30, 20, -120);
    glEnd();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D);
}

static void post(double t, int w, int h)
{
    ortho_begin(w, h);
    glEnable(GL_TEXTURE_2D);
    /* Film grain: 2 x grain x picture, so mid grey changes nothing. */
    glBindTexture(GL_TEXTURE_2D, t_grain);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
    unsigned f = (unsigned)(t * 24);
    float ox = hashf(f * 2), oy = hashf(f * 2 + 1), sx = w / 128.0f, sy = h / 128.0f;
    glBegin(GL_QUADS);
    glTexCoord2f(ox, oy);           glVertex2f(0, 0);
    glTexCoord2f(ox + sx, oy);      glVertex2f(w, 0);
    glTexCoord2f(ox + sx, oy + sy); glVertex2f(w, h);
    glTexCoord2f(ox, oy + sy);      glVertex2f(0, h);
    glEnd();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
    /* The vignette: darker towards the edges, in vertex colours on a grid
     * whose clear middle is not drawn at all (each pixel costs). */
    enum { GX = 16, GY = 10 };
    float va[GY + 1][GX + 1];
    for (int j = 0; j <= GY; j++)
        for (int i = 0; i <= GX; i++) {
            float dx = 2.0f * i / GX - 1, dy = 2.0f * j / GY - 1;
            float r = sqrtf(dx * dx * 0.8f + dy * dy * 1.1f);
            va[j][i] = 0.85f * smooth01((r - 0.4f) / 0.75f);
        }
    glBegin(GL_QUADS);
    for (int j = 0; j < GY; j++)
        for (int i = 0; i < GX; i++) {
            if (va[j][i] + va[j][i + 1] + va[j + 1][i] + va[j + 1][i + 1] < 0.004f)
                continue;
            float x0 = (float)w * i / GX, x1 = (float)w * (i + 1) / GX;
            float y0 = (float)h * j / GY, y1 = (float)h * (j + 1) / GY;
            glColor4f(0, 0.01f, 0.02f, va[j][i]);         glVertex2f(x0, y0);
            glColor4f(0, 0.01f, 0.02f, va[j][i + 1]);     glVertex2f(x1, y0);
            glColor4f(0, 0.01f, 0.02f, va[j + 1][i + 1]); glVertex2f(x1, y1);
            glColor4f(0, 0.01f, 0.02f, va[j + 1][i]);     glVertex2f(x0, y1);
        }
    glEnd();
    ortho_end();
}

/* ---- the level ------------------------------------------------------------- */

static void noir_init(void)
{
    t_brick = make_brick();
    t_concrete = make_concrete();
    t_road = make_road();
    t_paving = make_paving();
    t_shutter = make_shutter();
    t_blinds = make_blinds();
    t_cloud = make_cloud();
    t_grain = make_grain();
    t_soft = tex_soft();
    build_walls();
    build_road();
    build_props();
}

static void noir_draw(double t, int w, int h)
{
    float x = (float)(t / LEVEL_SECONDS);
    float u = 1 - powf(1 - x, 1.5f);                    /* slower towards the end */
    vec3 eye = path_point(cam_path, CAM_POINTS, u);
    vec3 at = path_point(cam_path, CAM_POINTS, clampf(u + 0.08f, 0, 1));
    at.z -= 6;
    float step = (float)t * 1.8f * 3.14159f * (1 - 0.6f * x);
    eye.y += 0.03f * fabsf(sinf(step));
    /* Eyes on the wet street, up at the fire escape on the way past. */
    float lookup = smooth01((x - 0.45f) / 0.1f) * (1 - smooth01((x - 0.62f) / 0.1f));
    at.y = 1.5f + 3.0f * lookup;
    at.x += 1.3f * lookup;
    float tube_on = tube_at(t);

    GLfloat fogc[4] = { 0.04f, 0.055f, 0.085f, 1 };
    glClearColor(fogc[0], fogc[1], fogc[2], 1);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    gluPerspective(60, (double)w / (h > 0 ? h : 1), 0.1, 160);
    glMatrixMode(GL_MODELVIEW);
    gluLookAt(eye.x, eye.y, eye.z, at.x, at.y, at.z, 0, 1, 0);
    vec3 right, up;
    camera_axes(&right, &up);

    glFogi(GL_FOG_MODE, GL_EXP2);
    glFogf(GL_FOG_DENSITY, 0.016f);
    glFogfv(GL_FOG_COLOR, fogc);
    glEnable(GL_FOG);

    /* 1. The road, into the stencil buffer only. */
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 1);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glCallList(l_road);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);

    /* 2. The scene upside down below it, only where the road is. */
    glStencilFunc(GL_EQUAL, 1, 1);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glPushMatrix();
    glScalef(1, -1, 1);
    GLdouble above[4] = { 0, 1, 0, 0 };
    glClipPlane(GL_CLIP_PLANE0, above);
    glEnable(GL_CLIP_PLANE0);
    /* Sprites face the camera after the mirroring, and stretch down the
     * wet street as reflected lights do. */
    vec3 mright = v3(right.x, -right.y, right.z), mup = v3(up.x, -up.y, up.z);
    scene(t, tube_on, mright, mup, 4.5f);
    glDisable(GL_CLIP_PLANE0);
    glPopMatrix();
    glDisable(GL_STENCIL_TEST);

    /* 3. The road over it: wet, see-through as its alpha says. */
    lights(tube_on);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    GLfloat wet[4] = { 0.9f, 0.9f, 0.9f, 1 }, none[4] = { 0, 0, 0, 1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, wet);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 18);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_road);
    glEnable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
    glCallList(l_road);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, none);

    /* 4. The scene. */
    scene(t, tube_on, right, up, 1);

    /* 5. What is see-through, last: sky, beams, steam, drizzle. */
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    sky(t);
    beams();
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    steam(t, right, up);
    glDisable(GL_TEXTURE_2D);
    drizzle(t, eye);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_FOG);

    post(t, w, h);
}

static void noir_done(void)
{
    GLuint tex[] = { t_brick, t_concrete, t_road, t_paving, t_shutter, t_blinds, t_cloud, t_soft, t_grain };
    glDeleteTextures(9, tex);
    glDeleteLists(l_walls, 1);
    glDeleteLists(l_road, 1);
    glDeleteLists(l_props, 1);
}

const struct level level_noir = {
    "NIGHT RAIN", "AFTER MIDNIGHT, AFTER THE RAIN",
    noir_init, noir_draw, noir_done,
};
