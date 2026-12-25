/*
 * wonder.c - level 3, "Down the Lane": the alley as a dream. A path of
 * checkered tiles floats in a violet sky, rising into place ahead; crooked
 * houses and giant mushrooms stand on floating islands; cards, teacups and
 * bubbles drift by, fairies fly ahead, and halfway the walker shrinks. At
 * the end a door of light opens under a huge clock.
 *
 * What it draws with:
 * - evaluators: each mushroom cap is four bicubic patches (glMap2f, vertex
 *   and texture coordinates, GL_AUTO_NORMAL, glEvalMesh2); the fairies'
 *   trails are Bezier curves (glMap1f, glEvalMesh1) with line stipple;
 * - sphere maps (glTexGen GL_SPHERE_MAP): porcelain and brass, and bubbles
 *   added over the scene;
 * - two-sided lighting (GL_LIGHT_MODEL_TWO_SIDE) and culling for the
 *   cards, a different texture on each side;
 * - three coloured point lights that fly (the fairies), one at the door;
 * - GL_EXP fog, a mipmapped marble on the tiles, the texture matrix turning
 *   the vortex in the sky, a camera that rolls and a field of view that
 *   widens as the walker shrinks.
 */
#include "demo.h"

#include <math.h>

#define PI 3.14159265f
#define DOOR_Z -68.0f

static GLuint t_marble, t_spots, t_cards, t_env, t_rainbow, t_swirl, t_soft;
static GLuint l_houses;

static float lane_x(float z) { return 1.4f * sinf(z * 0.09f); }

/* ---- textures -------------------------------------------------------------- */

static GLuint make_marble(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float n = fbm(x / 32.0f, y / 32.0f, 5, 4, 61);
            float vein = fabsf(sinf((x + y) / 18.0f + n * 9));
            float v = 0.78f + 0.22f * powf(vein, 0.3f);
            img_set(&im, x, y, v, v * 0.97f, v, 1);
        }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_spots(void)
{
    /* White spots, alpha 1, on alpha 0: with GL_DECAL the cap keeps its lit
     * colour between them, and the spots shine. */
    struct img im = img_new(128, 128);
    for (int i = 0; i < 9; i++) {
        float cx = hashf(i * 3 + 1) * 128, cy = 16 + hashf(i * 3 + 2) * 84;
        float r = 6 + hashf(i * 3 + 3) * 8;
        for (int y = (int)(cy - r - 2); y <= cy + r + 2; y++)
            for (int x = (int)(cx - r - 2); x <= cx + r + 2; x++) {
                float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy) * 1.4f);
                if (d < r)
                    img_set(&im, x, y, 1, 0.97f, 0.9f, clampf(r - d, 0, 1));
            }
    }
    return tex_from(&im, TEX_MIPMAP);
}

static int in_heart(float x, float y)      /* y up: lobes above, point below */
{
    float a = x * x + y * y - 1;
    return a * a * a - x * x * y * y * y <= 0;
}

static int in_suit(int suit, float x, float y)   /* x, y in -1..1, y up */
{
    switch (suit) {
    case 0:
        return in_heart(x * 1.2f, y * 1.2f + 0.1f);
    case 1:
        return fabsf(x) * 1.3f + fabsf(y) < 1;
    case 2: {
        int top = in_heart(x * 1.25f, -y * 1.25f + 0.35f);
        int stem = fabsf(x) < 0.08f + (-0.4f - y) * 0.4f && y < -0.4f && y > -0.95f;
        return top || stem;
    }
    default: {
        float d1 = x * x + (y - 0.4f) * (y - 0.4f);
        float d2 = (x - 0.42f) * (x - 0.42f) + (y + 0.1f) * (y + 0.1f);
        float d3 = (x + 0.42f) * (x + 0.42f) + (y + 0.1f) * (y + 0.1f);
        int stem = fabsf(x) < 0.08f + (-0.3f - y) * 0.45f && y < -0.1f && y > -0.95f;
        return d1 < 0.17f || d2 < 0.17f || d3 < 0.17f || stem;
    }
    }
}

static GLuint make_cards(void)
{
    /* Eight slots of 64x128: hearts, diamonds, spades, clubs, the back. */
    struct img im = img_new(512, 128);
    for (int slot = 0; slot < 5; slot++)
        for (int y = 0; y < 128; y++)
            for (int x = 0; x < 64; x++) {
                float cx = (x - 31.5f) / 32, cy = (63.5f - y) / 64;
                float ex = fabsf(cx) - 0.82f, ey = fabsf(cy) - 0.9f;   /* rounded corners */
                int inside = (ex < 0 && ey < 0) || (ex * ex + ey * ey < 0.012f);
                float r = 0.97f, g = 0.95f, b = 0.9f;
                if (!inside) {
                    r = g = b = 0.97f;
                } else if (slot == 4) {             /* the back: red lattice */
                    int lat = ((int)((cx + cy) * 10 + 20) + (int)((cx - cy) * 10 + 20)) & 1;
                    int border = fabsf(cx) > 0.72f || fabsf(cy) > 0.82f;
                    r = border ? 0.95f : lat ? 0.75f : 0.55f;
                    g = border ? 0.92f : 0.08f;
                    b = border ? 0.88f : 0.15f;
                } else {
                    int red = slot < 2;
                    int big = in_suit(slot, cx / 0.5f, cy / 0.5f);
                    int corner = in_suit(slot, (cx + 0.6f) / 0.16f, (cy - 0.72f) / 0.16f)
                                 || in_suit(slot, (0.6f - cx) / 0.16f, (-cy - 0.72f) / 0.16f);
                    if (big || corner) {
                        r = red ? 0.85f : 0.08f;
                        g = red ? 0.1f : 0.06f;
                        b = red ? 0.2f : 0.12f;
                    }
                }
                img_set(&im, slot * 64 + x, y, r, g, b, 1);
            }
    return tex_from(&im, TEX_MIPMAP);
}

static GLuint make_env(void)
{
    /* A sphere map of a lilac room: light above, dusk below, two windows. */
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float nx = (x - 63.5f) / 64, ny = (y - 63.5f) / 64, r2 = nx * nx + ny * ny;
            float up = ny * 0.5f + 0.5f;
            float r = 0.35f + 0.6f * up, g = 0.25f + 0.55f * up, b = 0.5f + 0.5f * up;
            float w1 = (nx + 0.35f) * (nx + 0.35f) + (ny - 0.45f) * (ny - 0.45f);
            float w2 = (nx - 0.5f) * (nx - 0.5f) + (ny - 0.1f) * (ny - 0.1f);
            if (w1 < 0.02f || w2 < 0.008f)
                r = g = b = 1.0f;
            if (r2 > 1)
                r = g = b = 0.4f;
            img_set(&im, x, y, r, g, b, 1);
        }
    return tex_from(&im, TEX_CLAMP);
}

static GLuint make_rainbow(void)
{
    /* For bubbles: thin-film colours, strongest at the rim. */
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float nx = (x - 63.5f) / 64, ny = (y - 63.5f) / 64, rr = sqrtf(nx * nx + ny * ny);
            float hue = atan2f(ny, nx) * 1.5f + rr * 9;
            float rim = clampf((rr - 0.55f) / 0.45f, 0, 1);
            float a = 0.15f + 0.85f * rim * rim;
            float spec = (nx + 0.35f) * (nx + 0.35f) + (ny - 0.4f) * (ny - 0.4f) < 0.01f ? 1 : 0;
            img_set(&im, x, y, (0.5f + 0.5f * sinf(hue)) * a + spec,
                    (0.5f + 0.5f * sinf(hue + 2.1f)) * a + spec,
                    (0.5f + 0.5f * sinf(hue + 4.2f)) * a + spec, 1);
        }
    return tex_from(&im, TEX_CLAMP);
}

static GLuint make_swirl(void)
{
    struct img im = img_new(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float nx = (x - 63.5f) / 64, ny = (y - 63.5f) / 64, r = sqrtf(nx * nx + ny * ny);
            float a = atan2f(ny, nx);
            float arm = 0.5f + 0.5f * sinf(a * 5 + r * 14);
            float fall = clampf(1 - r, 0, 1);
            img_set(&im, x, y, 1, 0.6f + 0.4f * arm, 0.9f, fall * (0.25f + 0.75f * arm) * fall);
        }
    return tex_from(&im, TEX_CLAMP | TEX_MIPMAP);
}

/* ---- islands, houses ---------------------------------------------------------- */

static void island(float x, float z, float r)
{
    glPushMatrix();
    glTranslatef(x, 0, z);
    glRotatef(-90, 1, 0, 0);
    glColor3f(0.45f, 0.75f, 0.45f);                 /* grass */
    gluDisk(quadric(), 0, r, 18, 1);
    glRotatef(180, 1, 0, 0);
    glColor3f(0.42f, 0.3f, 0.38f);                  /* rock, down to a point */
    gluCylinder(quadric(), r, 0.05, r * 2.2f, 12, 4);
    glPopMatrix();
}

static void crooked_house(float x, float z, unsigned seed, float facing)
{
    static const float pastel[][3] = { { 0.8f, 0.65f, 0.95f }, { 0.6f, 0.92f, 0.8f },
                                       { 1, 0.65f, 0.75f }, { 1, 0.92f, 0.55f },
                                       { 0.55f, 0.8f, 1 }, { 1, 0.75f, 0.5f } };
    island(x, z, 2.4f);
    glPushMatrix();
    glTranslatef(x, 0, z);
    int floors = 2 + (int)(hash32(seed) % 3);
    float w = 2.2f + hashf(seed + 1) * 0.8f;
    for (int f = 0; f < floors; f++) {
        float h = 2.4f + hashf(seed + 10 + f) * 1.4f;
        const float *c = pastel[(seed + f) % 6];
        glRotatef((hashf(seed + 20 + f) - 0.5f) * 30, 0, 1, 0);
        glRotatef((hashf(seed + 30 + f) - 0.5f) * 14, 0, 0, 1);
        glColor3fv(c);
        box(-w / 2, 0, -w / 2, w / 2, h, w / 2, 1);
        /* Round windows, glowing, on the side towards the lane. */
        glDisable(GL_LIGHTING);
        for (int k = 0; k < 2; k++) {
            float wz = (k ? 0.45f : -0.45f) * w * 0.8f;
            glColor3f(1, 0.85f, 0.45f);
            glPushMatrix();
            glTranslatef(facing * (w / 2 + 0.01f), h * 0.55f, wz);
            glRotatef(facing * 90, 0, 1, 0);
            gluDisk(quadric(), 0, 0.32, 12, 1);
            glColor3f(0.35f, 0.2f, 0.3f);
            gluDisk(quadric(), 0.32, 0.4, 12, 1);
            glPopMatrix();
        }
        glEnable(GL_LIGHTING);
        glTranslatef(0, h, 0);
        w *= 0.85f + hashf(seed + 40 + f) * 0.2f;
    }
    /* A crooked roof, and a chimney. */
    glColor3f(0.45f, 0.2f, 0.45f);
    glRotatef((hashf(seed + 50) - 0.5f) * 30, 0, 0, 1);
    glPushMatrix();
    glRotatef(-90, 1, 0, 0);
    gluCylinder(quadric(), w * 0.8f, 0.0, w * 1.1f, 4, 1);
    glPopMatrix();
    glColor3f(0.6f, 0.35f, 0.35f);
    box(w * 0.15f, 0, -0.15f, w * 0.15f + 0.3f, w * 0.9f + 0.6f, 0.15f, 1);
    glPopMatrix();
}

static void build_houses(void)
{
    l_houses = glGenLists(1);
    glNewList(l_houses, GL_COMPILE);
    for (int i = 0; i < 12; i++) {
        float z = 2 - i * 6.0f;
        crooked_house(lane_x(z) - 7.0f - hashf(i) * 1.5f, z, (unsigned)i * 7 + 1, 1);
        float z2 = z - 3;
        crooked_house(lane_x(z2) + 7.0f + hashf(i + 99) * 1.5f, z2, (unsigned)i * 7 + 400, -1);
    }
    glEndList();
}

/* ---- mushrooms: evaluated patches ------------------------------------------------ */

struct mush { float x, z, height, R, r, g, b; };
static const struct mush mushrooms[] = {
    { -3.6f, -5, 3.2f, 1.6f, 0.9f, 0.15f, 0.2f }, { 3.8f, -11, 4.5f, 2.2f, 0.3f, 0.7f, 0.9f },
    { -4.0f, -20, 5.5f, 2.6f, 0.95f, 0.4f, 0.7f }, { 3.4f, -27, 2.6f, 1.3f, 0.9f, 0.15f, 0.2f },
    { -3.4f, -35, 3.8f, 1.9f, 0.55f, 0.35f, 0.9f }, { 4.0f, -42, 6.0f, 2.8f, 0.95f, 0.5f, 0.2f },
    { -3.8f, -50, 4.2f, 2.0f, 0.3f, 0.7f, 0.9f }, { 3.6f, -57, 3.4f, 1.7f, 0.9f, 0.15f, 0.2f },
};
#define MUSHROOMS ((int)(sizeof mushrooms / sizeof mushrooms[0]))

static void draw_mushrooms(double t)
{
    glEnable(GL_AUTO_NORMAL);
    glEnable(GL_MAP2_VERTEX_3);
    glEnable(GL_MAP2_TEXTURE_COORD_2);
    glMapGrid2f(8, 0, 1, 6, 0, 1);
    GLfloat spec[4] = { 0.5f, 0.5f, 0.5f, 1 }, none[4] = { 0, 0, 0, 1 };
    for (int i = 0; i < MUSHROOMS; i++) {
        const struct mush *m = &mushrooms[i];
        float x = lane_x(m->z) + m->x, sway = 3 * sinf((float)t * 0.8f + i);
        island(x, m->z, m->R * 0.9f);
        glPushMatrix();
        glTranslatef(x, 0, m->z);
        glRotatef(sway, 0, 0, 1);
        glColor3f(0.95f, 0.92f, 0.85f);             /* the stem */
        glPushMatrix();
        glRotatef(-90, 1, 0, 0);
        gluCylinder(quadric(), m->R * 0.22f, m->R * 0.16f, m->height, 10, 3);
        glPopMatrix();
        glTranslatef(0, m->height, 0);
        glColor3f(m->r * 0.5f, m->g * 0.4f, m->b * 0.5f);   /* gills, underneath */
        glPushMatrix();
        glTranslatef(0, -0.18f * m->R * 0.5f, 0);
        glRotatef(90, 1, 0, 0);
        gluDisk(quadric(), m->R * 0.16f, m->R * 0.98f, 16, 1);
        glPopMatrix();
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, t_spots);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_DECAL);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
        glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 25);
        glColor3f(m->r, m->g, m->b);
        mushroom_cap(m->R, m->R * 0.5f);
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, none);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }
    glDisable(GL_MAP2_TEXTURE_COORD_2);
    glDisable(GL_MAP2_VERTEX_3);
    glDisable(GL_AUTO_NORMAL);
}

/* ---- the lane: tiles rising into place ------------------------------------------- */

static void tiles(vec3 eye)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_marble);
    GLfloat spec[4] = { 0.6f, 0.6f, 0.6f, 1 }, none[4] = { 0, 0, 0, 1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, spec);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 40);
    for (int row = 0; row < 74; row++) {
        float z = 4 - row;
        float ahead = eye.z - z;
        if (ahead < -4 || ahead > 46 || z < DOOR_Z - 1)
            continue;
        float rise = ahead > 15 ? ahead - 15 : 0;
        for (int col = 0; col < 3; col++) {
            float x = lane_x(z) + (col - 1);
            float drop = rise * rise * (0.04f + 0.03f * hashf(row * 3 + col));
            float spin = rise * (hashf(row * 7 + col) - 0.5f) * 14;
            if ((row + col) & 1)
                glColor3f(0.12f, 0.08f, 0.16f);
            else
                glColor3f(1, 0.97f, 1);
            glPushMatrix();
            glTranslatef(x, -drop, z);
            glRotatef(spin, 1, 0, 1);
            box(-0.49f, -0.3f, -0.49f, 0.49f, 0, 0.49f, 1);
            glPopMatrix();
        }
    }
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, none);
    glDisable(GL_TEXTURE_2D);
}

/* ---- what drifts --------------------------------------------------------------- */

static void cards(double t)
{
    /* Two-sided lighting, and culling to give each side its own picture. */
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);
    glEnable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_cards);
    glColor3f(1, 1, 1);
    for (int i = 0; i < 26; i++) {
        float z = 2 - i * 2.6f;
        float side = (i & 1) ? 1 : -1;
        float x = lane_x(z) + side * (2.2f + hashf(i * 5) * 2.5f);
        float y = 1.2f + hashf(i * 5 + 1) * 3.5f + 0.4f * sinf((float)t * 0.9f + i);
        float s0 = (i % 4) / 8.0f, s1 = s0 + 1 / 8.0f;
        glPushMatrix();
        glTranslatef(x, y, z);
        glRotatef((float)t * (30 + 20 * hashf(i * 5 + 2)) + i * 40, 0.3f, 1, 0.2f);
        glRotatef(20 * sinf((float)t + i), 1, 0, 0);
        glScalef(0.45f, 0.62f, 1);
        glNormal3f(0, 0, 1);
        glCullFace(GL_BACK);                         /* the face */
        glBegin(GL_QUADS);
        glTexCoord2f(s0, 0); glVertex3f(-1, -1, 0);
        glTexCoord2f(s1, 0); glVertex3f(1, -1, 0);
        glTexCoord2f(s1, 1); glVertex3f(1, 1, 0);
        glTexCoord2f(s0, 1); glVertex3f(-1, 1, 0);
        glEnd();
        glCullFace(GL_FRONT);                        /* the back */
        glBegin(GL_QUADS);
        glTexCoord2f(0.5f, 0);    glVertex3f(-1, -1, 0);
        glTexCoord2f(0.625f, 0);  glVertex3f(1, -1, 0);
        glTexCoord2f(0.625f, 1);  glVertex3f(1, 1, 0);
        glTexCoord2f(0.5f, 1);    glVertex3f(-1, 1, 0);
        glEnd();
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);
    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);
}

static void revolve(const float (*prof)[2], int n, int segs)
{
    /* A surface of revolution about y from (radius, height) points. */
    for (int j = 0; j + 1 < n; j++) {
        float dr = prof[j + 1][0] - prof[j][0], dh = prof[j + 1][1] - prof[j][1];
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= segs; i++) {
            float a = i * 2 * PI / segs, c = cosf(a), s = sinf(a);
            glNormal3f(c * dh, -dr, s * dh);
            glVertex3f(c * prof[j + 1][0], prof[j + 1][1], s * prof[j + 1][0]);
            glVertex3f(c * prof[j][0], prof[j][1], s * prof[j][0]);
        }
        glEnd();
    }
}

static void teacups(double t)
{
    static const float cup[][2] = { { 0.0f, 0.0f }, { 0.22f, 0.0f }, { 0.3f, 0.08f },
                                    { 0.36f, 0.25f }, { 0.4f, 0.42f }, { 0.37f, 0.42f },
                                    { 0.33f, 0.26f }, { 0.25f, 0.12f }, { 0.0f, 0.1f } };
    static const float saucer[][2] = { { 0.0f, -0.02f }, { 0.55f, 0.02f }, { 0.6f, 0.07f },
                                       { 0.55f, 0.04f }, { 0.0f, 0.0f } };
    /* Porcelain: lit, and the room reflected (sphere map) on top. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_env);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);
    for (int i = 0; i < 7; i++) {
        float z = -3 - i * 9.0f, side = (i & 1) ? -1 : 1;
        float x = lane_x(z) + side * (2.0f + hashf(i + 70));
        float y = 2.4f + hashf(i + 71) * 2 + 0.3f * sinf((float)t * 1.3f + i);
        glPushMatrix();
        glTranslatef(x, y, z);
        glRotatef((float)t * 25 + i * 50, 0, 1, 0);
        glRotatef(25 * sinf((float)t * 0.7f + i), 0, 0, 1);
        glScalef(1.4f, 1.4f, 1.4f);
        glColor3f(1, 0.85f, 0.92f);
        revolve(saucer, 5, 20);
        glTranslatef(0, 0.05f, 0);
        glColor3f(1, 1, 1);
        revolve(cup, 9, 20);
        glColor3f(0.9f, 0.4f, 0.6f);                 /* the handle */
        glPushMatrix();
        glTranslatef(0.42f, 0.24f, 0);
        glRotatef(90, 1, 0, 0);
        gluCylinder(quadric(), 0.03, 0.03, 0.02, 6, 1);
        glPopMatrix();
        for (int k = 0; k < 8; k++) {
            float a = (k / 7.0f - 0.5f) * PI;
            glPushMatrix();
            glTranslatef(0.37f + 0.12f * cosf(a), 0.24f + 0.11f * sinf(a), 0);
            gluSphere(quadric(), 0.03, 6, 4);
            glPopMatrix();
        }
        glPopMatrix();
    }
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_2D);
}

static void sky_clock(double t)
{
    /* A pocket watch in the sky, going backwards, past the door. */
    glPushMatrix();
    glTranslatef(lane_x(DOOR_Z), 13, DOOR_Z - 30);
    glRotatef(-8, 0, 0, 1);
    glDisable(GL_LIGHTING);
    glColor3f(1, 0.95f, 0.85f);
    gluDisk(quadric(), 0, 8, 40, 1);
    glColor3f(0.25f, 0.15f, 0.3f);
    for (int i = 0; i < 60; i++) {
        float a = i * PI / 30, len = i % 5 ? 0.5f : 1.3f, wdt = i % 5 ? 0.06f : 0.18f;
        float c = cosf(a), s = sinf(a);
        glBegin(GL_QUADS);
        glVertex3f(c * 7.4f - s * wdt, s * 7.4f + c * wdt, 0.02f);
        glVertex3f(c * 7.4f + s * wdt, s * 7.4f - c * wdt, 0.02f);
        glVertex3f(c * (7.4f - len) + s * wdt, s * (7.4f - len) - c * wdt, 0.02f);
        glVertex3f(c * (7.4f - len) - s * wdt, s * (7.4f - len) + c * wdt, 0.02f);
        glEnd();
    }
    float hands[2] = { -(float)t * 1.2f, -(float)t * 0.1f };
    float lens[2] = { 6.2f, 4.2f }, wds[2] = { 0.12f, 0.25f };
    for (int i = 0; i < 2; i++) {
        float c = cosf(hands[i] + PI / 2), s = sinf(hands[i] + PI / 2);
        glBegin(GL_TRIANGLES);
        glVertex3f(-s * wds[i], c * wds[i], 0.04f);
        glVertex3f(s * wds[i], -c * wds[i], 0.04f);
        glVertex3f(c * lens[i], s * lens[i], 0.04f);
        glEnd();
    }
    glEnable(GL_LIGHTING);
    /* The brass rim, reflecting the room. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_env);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glColor3f(1, 0.8f, 0.35f);
    gluCylinder(quadric(), 8.6, 8.6, 0.8, 40, 1);
    gluDisk(quadric(), 7.9, 8.6, 40, 1);
    glTranslatef(0, 9.2f, 0.3f);
    glRotatef(90, 0, 1, 0);
    gluCylinder(quadric(), 0.8, 0.8, 1.2, 16, 1);       /* the crown */
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

static void door(double t)
{
    float x = lane_x(DOOR_Z);
    glColor3f(0.55f, 0.3f, 0.55f);
    box(x - 0.9f, 0, DOOR_Z - 0.2f, x - 0.65f, 2.5f, DOOR_Z + 0.2f, 1);
    box(x + 0.65f, 0, DOOR_Z - 0.2f, x + 0.9f, 2.5f, DOOR_Z + 0.2f, 1);
    box(x - 0.9f, 2.5f, DOOR_Z - 0.2f, x + 0.9f, 2.8f, DOOR_Z + 0.2f, 1);
    glDisable(GL_LIGHTING);
    float pulse = 0.85f + 0.15f * sinf((float)t * 4);
    glColor3f(1, 0.95f * pulse, 0.75f * pulse);
    glBegin(GL_QUADS);
    glVertex3f(x - 0.65f, 0, DOOR_Z);
    glVertex3f(x + 0.65f, 0, DOOR_Z);
    glVertex3f(x + 0.65f, 2.5f, DOOR_Z);
    glVertex3f(x - 0.65f, 2.5f, DOOR_Z);
    glEnd();
    glEnable(GL_LIGHTING);
}

static vec3 fairy_at(int i, double t)
{
    /* Ahead of the walker, weaving. */
    float z = 3 - (float)t * 2.15f - 4.5f - i * 1.7f;
    float a = (float)t * (1.1f + i * 0.3f) + i * 2.1f;
    return v3(lane_x(z) + 1.6f * sinf(a), 1.9f + 0.7f * sinf(a * 1.7f + i), z + 0.8f * cosf(a));
}

static const float fairy_col[3][3] = { { 1, 0.35f, 0.9f }, { 0.3f, 0.95f, 1 }, { 1, 0.85f, 0.3f } };

static void lights(double t)
{
    GLfloat amb[4] = { 0.38f, 0.3f, 0.45f, 1 };
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    light_point(GL_LIGHT0, v3(0.3f, 1, 0.6f), 0, 0.55f, 0.5f, 0.7f, 0, 0);
    for (int i = 0; i < 3; i++)
        light_point(GL_LIGHT1 + i, fairy_at(i, t), 1, fairy_col[i][0] * 1.6f,
                    fairy_col[i][1] * 1.6f, fairy_col[i][2] * 1.6f, 0.2f, 0.12f);
    light_point(GL_LIGHT4, v3(lane_x(DOOR_Z), 1.4f, DOOR_Z + 1), 1, 1.6f, 1.4f, 0.9f, 0.05f, 0.02f);
}

static void glows(double t, vec3 eye, vec3 right, vec3 up)
{
    glBegin(GL_QUADS);
    for (int i = 0; i < 3; i++) {                       /* the fairies */
        vec3 p = fairy_at(i, t);
        glColor4f(fairy_col[i][0], fairy_col[i][1], fairy_col[i][2], 0.9f);
        billboard(p, right, up, 0.6f, 0.6f);
        glColor4f(fairy_col[i][0], fairy_col[i][1], fairy_col[i][2], 0.3f);
        billboard(p, right, up, 2.2f, 2.2f);
    }
    float x = lane_x(DOOR_Z);                           /* the door */
    glColor4f(1, 0.9f, 0.6f, 0.5f);
    billboard(v3(x, 1.3f, DOOR_Z + 0.3f), right, up, 5, 6);
    /* Pink clouds in the void below. */
    for (int i = 0; i < 16; i++) {
        float z = eye.z + 6 - i * 4.5f + fmodf((float)t * 0.6f, 4.5f);
        float cx = lane_x(z) + (hashf(i + 300) - 0.5f) * 18;
        float cy = -6 - hashf(i + 301) * 5;
        glColor4f(1, 0.6f, 0.85f, 0.35f);
        billboard(v3(cx, cy, z), right, up, 9, 5);
    }
    glEnd();

    /* Fireflies. */
    glPointSize(3);
    glBegin(GL_POINTS);
    for (int i = 0; i < 140; i++) {
        float z = eye.z + 4 - hashf(i * 3) * 40;
        float a = (float)t * (0.5f + hashf(i * 3 + 1)) + i;
        float x = lane_x(z) + (hashf(i * 3 + 2) - 0.5f) * 14 + 0.4f * sinf(a);
        float y = 0.3f + hashf(i * 7) * 6 + 0.3f * cosf(a * 1.3f);
        float blink = 0.5f + 0.5f * sinf((float)t * 3 + i * 1.7f);
        glColor4f(1, 0.95f, 0.6f, blink);
        glVertex3f(x, y, z);
    }
    glEnd();
    glPointSize(1);
}

static void trails(double t)
{
    /* Each fairy's way over the last half second: a Bezier curve through
     * where it was, evaluated as a dotted line. */
    glEnable(GL_MAP1_VERTEX_3);
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(2, 0x3333);
    glLineWidth(2);
    glMapGrid1f(24, 0, 1);
    for (int i = 0; i < 3; i++) {
        GLfloat ctl[4][3];
        for (int k = 0; k < 4; k++) {
            vec3 p = fairy_at(i, t - k * 0.18);
            ctl[k][0] = p.x;
            ctl[k][1] = p.y;
            ctl[k][2] = p.z;
        }
        glMap1f(GL_MAP1_VERTEX_3, 0, 1, 3, 4, &ctl[0][0]);
        glColor4f(fairy_col[i][0], fairy_col[i][1], fairy_col[i][2], 0.8f);
        glEvalMesh1(GL_LINE, 0, 24);
    }
    glLineWidth(1);
    glDisable(GL_LINE_STIPPLE);
    glDisable(GL_MAP1_VERTEX_3);
}

static void bubbles(double t)
{
    /* The film's colours, added: a sphere map on spheres. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_rainbow);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_SPHERE_MAP);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glColor4f(1, 1, 1, 0.9f);
    for (int i = 0; i < 16; i++) {
        float z = 1 - i * 4.3f;
        float y = fmodf((float)t * (0.25f + 0.2f * hashf(i + 500)) + hashf(i + 501) * 7, 7);
        float x = lane_x(z) + (hashf(i + 502) - 0.5f) * 6 + 0.3f * sinf((float)t + i);
        float r = 0.25f + hashf(i + 503) * 0.35f;
        glPushMatrix();
        glTranslatef(x, y, z);
        gluSphere(quadric(), r, 14, 10);
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_2D);
}

static void petals(double t, vec3 eye)
{
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 160; i++) {
        float z = eye.z + 3 - hashf(i * 4) * 24;
        float fall = fmodf((float)t * (0.6f + 0.4f * hashf(i * 4 + 1)) + hashf(i * 4 + 2) * 8, 8);
        float y = 7 - fall;
        float a = (float)t * 2 + i;
        float x = lane_x(z) + (hashf(i * 4 + 3) - 0.5f) * 9 + 0.5f * sinf(a * 0.7f);
        float c = cosf(a) * 0.07f, s = sinf(a) * 0.07f;
        glColor4f(1, 0.35f + 0.3f * hashf(i), 0.55f, 0.85f);
        glVertex3f(x - c, y - s, z);
        glVertex3f(x + c, y + s * 0.5f, z + s);
        glColor4f(1, 0.75f, 0.85f, 0.85f);
        glVertex3f(x + s, y + c * 1.5f, z - c);
    }
    glEnd();
}

static void sky(double t, int w, int h)
{
    ortho_begin(w, h);
    glBegin(GL_QUADS);
    glColor3f(0.1f, 0.05f, 0.25f);
    glVertex2f(0, 0);
    glVertex2f(w, 0);
    glColor3f(0.55f, 0.3f, 0.6f);
    glVertex2f(w, h * 0.5f);
    glVertex2f(0, h * 0.5f);
    glVertex2f(0, h * 0.5f);
    glVertex2f(w, h * 0.5f);
    glColor3f(0.6f, 0.38f, 0.62f);
    glVertex2f(w, h);
    glVertex2f(0, h);
    glEnd();
    glPointSize(2);
    glBegin(GL_POINTS);                                 /* stars, twinkling */
    for (int i = 0; i < 90; i++) {
        float tw = 0.5f + 0.5f * sinf((float)t * (1 + hashf(i + 9)) * 3 + i);
        glColor4f(1, 1, 1, tw * 0.9f);
        glVertex2f(hashf(i * 2) * w, hashf(i * 2 + 1) * h * 0.45f);
    }
    glEnd();
    glPointSize(1);
    ortho_end();
}

static void vortex(double t)
{
    /* Behind the clock: a swirl, turned by the texture matrix. */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_swirl);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glTranslatef(0.5f, 0.5f, 0);
    glRotatef((float)t * 25, 0, 0, 1);
    glTranslatef(-0.5f, -0.5f, 0);
    glMatrixMode(GL_MODELVIEW);
    float x = lane_x(DOOR_Z), z = DOOR_Z - 45;
    glColor4f(1, 0.7f, 1, 0.8f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex3f(x - 40, 13 - 40, z);
    glTexCoord2f(1, 0); glVertex3f(x + 40, 13 - 40, z);
    glTexCoord2f(1, 1); glVertex3f(x + 40, 13 + 40, z);
    glTexCoord2f(0, 1); glVertex3f(x - 40, 13 + 40, z);
    glEnd();
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D);
}

static void rays(double t)
{
    /* Light from the door, turning. */
    float x = lane_x(DOOR_Z);
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < 14; i++) {
        float a = i * 2 * PI / 14 + (float)t * 0.3f, wdt = 0.08f;
        glColor4f(1, 0.9f, 0.6f, 0.35f);
        glVertex3f(x, 1.3f, DOOR_Z + 0.1f);
        glColor4f(1, 0.8f, 0.9f, 0);
        glVertex3f(x + 9 * cosf(a - wdt), 1.3f + 9 * sinf(a - wdt), DOOR_Z + 0.1f);
        glVertex3f(x + 9 * cosf(a + wdt), 1.3f + 9 * sinf(a + wdt), DOOR_Z + 0.1f);
    }
    glEnd();
}

/* ---- the level --------------------------------------------------------------- */

static void wonder_init(void)
{
    t_marble = make_marble();
    t_spots = make_spots();
    t_cards = make_cards();
    t_env = make_env();
    t_rainbow = make_rainbow();
    t_swirl = make_swirl();
    t_soft = tex_soft();
    build_houses();
}

static void wonder_draw(double t, int w, int h)
{
    float x = (float)(t / LEVEL_SECONDS);
    float z = 3 - 63 * (x < 0.9f ? x / 0.9f * 0.93f : 0.93f + (x - 0.9f) / 0.1f * 0.07f);
    /* Shrinking from 11 s, small until 17, back by 20. */
    float small = smooth01((float)(t - 11) / 3) * (1 - smooth01((float)(t - 17) / 3));
    float height = 1.7f - 1.2f * small + 0.08f * sinf((float)t * 1.3f);
    vec3 eye = v3(lane_x(z), height, z);
    float look = smooth01((x - 0.75f) / 0.2f);          /* up at the clock, at the end */
    vec3 at = v3(lane_x(z - 6), height - 0.1f + 0.4f * small + look * 2.2f, z - 6);
    float roll = 0.1f * sinf((float)t * 0.45f);
    float fov = 60 + 18 * small;

    glClearColor(0.6f, 0.38f, 0.62f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sky(t, w, h);

    glMatrixMode(GL_PROJECTION);
    gluPerspective(fov, (double)w / (h > 0 ? h : 1), 0.05, 160);
    glMatrixMode(GL_MODELVIEW);
    gluLookAt(eye.x, eye.y, eye.z, at.x, at.y, at.z, sinf(roll), cosf(roll), 0);
    vec3 right, up;
    camera_axes(&right, &up);

    /* Far away, unfogged: the vortex and the clock. */
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    vortex(t);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    lights(t);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);
    sky_clock(t);

    GLfloat fogc[4] = { 0.6f, 0.38f, 0.62f, 1 };
    glFogi(GL_FOG_MODE, GL_EXP);
    glFogf(GL_FOG_DENSITY, 0.032f);
    glFogfv(GL_FOG_COLOR, fogc);
    glEnable(GL_FOG);

    glCallList(l_houses);
    draw_mushrooms(t);
    tiles(eye);
    door(t);
    cards(t);
    teacups(t);
    glDisable(GL_LIGHTING);

    /* What glows, added. */
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    rays(t);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t_soft);
    glows(t, eye, right, up);
    glDisable(GL_TEXTURE_2D);
    trails(t);
    bubbles(t);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    petals(t, eye);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_FOG);

    /* Through the door: the light takes the picture. */
    float white = smooth01((float)(t - 27.2) / 1.8f);
    if (white > 0) {
        ortho_begin(w, h);
        rect(0, 0, w, h, 1, 0.95f, 0.88f, white);
        ortho_end();
    }
}

static void wonder_done(void)
{
    GLuint tex[] = { t_marble, t_spots, t_cards, t_env, t_rainbow, t_swirl, t_soft };
    glDeleteTextures(7, tex);
    glDeleteLists(l_houses, 1);
}

const struct level level_wonder = {
    "DOWN THE LANE", "WHERE THE ALLEY DREAMS",
    wonder_init, wonder_draw, wonder_done,
};
