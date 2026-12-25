/*
 * util.c - the helpers every level uses: vectors, noise, procedural
 * textures, geometry with normals, a path, lights, 2D overlays, a small
 * font and a PNG writer.
 */
#include "demo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

void reset_state(void)
{
    static const GLenum off[] = {
        GL_LIGHTING, GL_FOG, GL_TEXTURE_1D, GL_TEXTURE_2D, GL_BLEND, GL_ALPHA_TEST,
        GL_STENCIL_TEST, GL_CULL_FACE, GL_COLOR_MATERIAL, GL_NORMALIZE,
        GL_TEXTURE_GEN_S, GL_TEXTURE_GEN_T, GL_POLYGON_OFFSET_FILL, GL_LINE_STIPPLE,
        GL_POLYGON_STIPPLE, GL_SCISSOR_TEST, GL_AUTO_NORMAL, GL_MAP2_VERTEX_3,
        GL_MAP2_TEXTURE_COORD_2,
    };
    for (unsigned i = 0; i < sizeof off / sizeof off[0]; i++)
        glDisable(off[i]);
    for (int i = 0; i < 8; i++)
        glDisable(GL_LIGHT0 + i);
    for (int i = 0; i < 6; i++)
        glDisable(GL_CLIP_PLANE0 + i);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glFrontFace(GL_CCW);
    glShadeModel(GL_SMOOTH);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1);
    glPointSize(1);
    glColor4f(1, 1, 1, 1);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

/* ---- vectors ---------------------------------------------------------- */

vec3 v3_add(vec3 a, vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
vec3 v3_sub(vec3 a, vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
vec3 v3_scale(vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }

vec3 v3_cross(vec3 a, vec3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

vec3 v3_norm(vec3 a)
{
    float l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
    return l > 0 ? v3_scale(a, 1 / l) : a;
}

float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

float smooth01(float x)
{
    x = clampf(x, 0, 1);
    return x * x * (3 - 2 * x);
}

/* ---- noise -------------------------------------------------------------- */

unsigned hash32(unsigned x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float hashf(unsigned x) { return (hash32(x) & 0xFFFFFF) / 16777216.0f; }

static float lattice(int x, int y, int period, unsigned seed)
{
    if (period > 0) {
        x = ((x % period) + period) % period;
        y = ((y % period) + period) % period;
    }
    return hashf((unsigned)x * 73856093U ^ (unsigned)y * 19349663U ^ seed * 83492791U);
}

float vnoise(float x, float y, int period, unsigned seed)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = lattice(xi, yi, period, seed), b = lattice(xi + 1, yi, period, seed);
    float c = lattice(xi, yi + 1, period, seed), d = lattice(xi + 1, yi + 1, period, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

float fbm(float x, float y, int octaves, int period, unsigned seed)
{
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; i++) {
        sum += amp * vnoise(x, y, period, seed + i * 101);
        norm += amp;
        x *= 2;
        y *= 2;
        period *= 2;
        amp *= 0.5f;
    }
    return sum / norm;
}

/* ---- pictures and textures --------------------------------------------- */

struct img img_new(int w, int h)
{
    struct img im = { w, h, calloc((size_t)w * h, 4) };
    return im;
}

static unsigned char byte01(float v) { return (unsigned char)(clampf(v, 0, 1) * 255 + 0.5f); }

void img_set(struct img *im, int x, int y, float r, float g, float b, float a)
{
    x = ((x % im->w) + im->w) % im->w;      /* wraps: tiles draw across edges */
    y = ((y % im->h) + im->h) % im->h;
    unsigned char *p = im->p + ((size_t)y * im->w + x) * 4;
    p[0] = byte01(r);
    p[1] = byte01(g);
    p[2] = byte01(b);
    p[3] = byte01(a);
}

void img_blend(struct img *im, int x, int y, float r, float g, float b, float a)
{
    x = ((x % im->w) + im->w) % im->w;
    y = ((y % im->h) + im->h) % im->h;
    unsigned char *p = im->p + ((size_t)y * im->w + x) * 4;
    a = clampf(a, 0, 1);
    p[0] = byte01(p[0] / 255.0f * (1 - a) + r * a);
    p[1] = byte01(p[1] / 255.0f * (1 - a) + g * a);
    p[2] = byte01(p[2] / 255.0f * (1 - a) + b * a);
    p[3] = byte01(p[3] / 255.0f + a * (1 - p[3] / 255.0f));
}

void img_free(struct img *im)
{
    free(im->p);
    im->p = NULL;
}

GLuint tex_from(struct img *im, int flags)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    GLint wrap = (flags & TEX_CLAMP) ? GL_CLAMP : GL_REPEAT;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (flags & TEX_NEAREST) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->p);
    } else if (flags & TEX_MIPMAP) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, im->w, im->h, GL_RGBA, GL_UNSIGNED_BYTE, im->p);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->p);
    }
    img_free(im);
    return t;
}

GLuint tex_soft(void)
{
    struct img im = img_new(64, 64);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = (x + 0.5f) / 32 - 1, dy = (y + 0.5f) / 32 - 1;
            float r = sqrtf(dx * dx + dy * dy);
            float a = r < 1 ? (1 - r) * (1 - r) : 0;
            img_set(&im, x, y, 1, 1, 1, a);
        }
    return tex_from(&im, TEX_CLAMP);
}

/* ---- geometry ----------------------------------------------------------- */

void quad_grid(vec3 p, vec3 a, vec3 b, int nu, int nv, float ts, float tt)
{
    vec3 n = v3_norm(v3_cross(a, b));
    glNormal3f(n.x, n.y, n.z);
    for (int j = 0; j < nv; j++) {
        float v0 = (float)j / nv, v1 = (float)(j + 1) / nv;
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= nu; i++) {
            float u = (float)i / nu;
            vec3 q0 = v3_add(p, v3_add(v3_scale(a, u), v3_scale(b, v0)));
            vec3 q1 = v3_add(p, v3_add(v3_scale(a, u), v3_scale(b, v1)));
            glTexCoord2f(u * ts, v0 * tt);
            glVertex3f(q0.x, q0.y, q0.z);
            glTexCoord2f(u * ts, v1 * tt);
            glVertex3f(q1.x, q1.y, q1.z);
        }
        glEnd();
    }
}

void box(float x0, float y0, float z0, float x1, float y1, float z1, float ts)
{
    float sx = (x1 - x0) / ts, sy = (y1 - y0) / ts, sz = (z1 - z0) / ts;
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);                        /* +z */
    glTexCoord2f(0, 0);   glVertex3f(x0, y0, z1);
    glTexCoord2f(sx, 0);  glVertex3f(x1, y0, z1);
    glTexCoord2f(sx, sy); glVertex3f(x1, y1, z1);
    glTexCoord2f(0, sy);  glVertex3f(x0, y1, z1);
    glNormal3f(0, 0, -1);                       /* -z */
    glTexCoord2f(0, 0);   glVertex3f(x1, y0, z0);
    glTexCoord2f(sx, 0);  glVertex3f(x0, y0, z0);
    glTexCoord2f(sx, sy); glVertex3f(x0, y1, z0);
    glTexCoord2f(0, sy);  glVertex3f(x1, y1, z0);
    glNormal3f(1, 0, 0);                        /* +x */
    glTexCoord2f(0, 0);   glVertex3f(x1, y0, z1);
    glTexCoord2f(sz, 0);  glVertex3f(x1, y0, z0);
    glTexCoord2f(sz, sy); glVertex3f(x1, y1, z0);
    glTexCoord2f(0, sy);  glVertex3f(x1, y1, z1);
    glNormal3f(-1, 0, 0);                       /* -x */
    glTexCoord2f(0, 0);   glVertex3f(x0, y0, z0);
    glTexCoord2f(sz, 0);  glVertex3f(x0, y0, z1);
    glTexCoord2f(sz, sy); glVertex3f(x0, y1, z1);
    glTexCoord2f(0, sy);  glVertex3f(x0, y1, z0);
    glNormal3f(0, 1, 0);                        /* top */
    glTexCoord2f(0, 0);   glVertex3f(x0, y1, z1);
    glTexCoord2f(sx, 0);  glVertex3f(x1, y1, z1);
    glTexCoord2f(sx, sz); glVertex3f(x1, y1, z0);
    glTexCoord2f(0, sz);  glVertex3f(x0, y1, z0);
    glNormal3f(0, -1, 0);                       /* bottom */
    glTexCoord2f(0, 0);   glVertex3f(x0, y0, z0);
    glTexCoord2f(sx, 0);  glVertex3f(x1, y0, z0);
    glTexCoord2f(sx, sz); glVertex3f(x1, y0, z1);
    glTexCoord2f(0, sz);  glVertex3f(x0, y0, z1);
    glEnd();
}

GLUquadric *quadric(void)
{
    static GLUquadric *q;
    if (!q) {
        q = gluNewQuadric();
        gluQuadricNormals(q, GLU_SMOOTH);
        gluQuadricTexture(q, GL_TRUE);
    }
    return q;
}

void camera_axes(vec3 *right, vec3 *up)
{
    GLfloat m[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, m);
    *right = v3(m[0], m[4], m[8]);
    *up = v3(m[1], m[5], m[9]);
}

void billboard(vec3 c, vec3 right, vec3 up, float sx, float sy)
{
    vec3 r = v3_scale(right, sx * 0.5f), u = v3_scale(up, sy * 0.5f);
    glTexCoord2f(0, 0); glVertex3f(c.x - r.x - u.x, c.y - r.y - u.y, c.z - r.z - u.z);
    glTexCoord2f(1, 0); glVertex3f(c.x + r.x - u.x, c.y + r.y - u.y, c.z + r.z - u.z);
    glTexCoord2f(1, 1); glVertex3f(c.x + r.x + u.x, c.y + r.y + u.y, c.z + r.z + u.z);
    glTexCoord2f(0, 1); glVertex3f(c.x - r.x + u.x, c.y - r.y + u.y, c.z - r.z + u.z);
}

void mushroom_cap(float R, float H)
{
    /* Four bicubic patches around: u goes round a quarter (a Bezier arc),
     * v from the rim to the top. */
    static const float prof[4][2] = { { 1.0f, -0.18f }, { 1.15f, 0.5f }, { 0.55f, 1.0f },
                                      { 0.01f, 1.0f } };
    const float k = 0.5523f;
    for (int q = 0; q < 4; q++) {
        float a0 = q * 3.14159265f / 2, a1 = a0 + 3.14159265f / 2;
        float ring[4][2] = {
            { cosf(a0), sinf(a0) },
            { cosf(a0) - k * sinf(a0), sinf(a0) + k * cosf(a0) },
            { cosf(a1) + k * sinf(a1), sinf(a1) - k * cosf(a1) },
            { cosf(a1), sinf(a1) },
        };
        GLfloat ctl[4][4][3], tc[2][2][2];
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                ctl[j][i][0] = ring[i][0] * prof[j][0] * R;
                ctl[j][i][1] = prof[j][1] * H;
                ctl[j][i][2] = ring[i][1] * prof[j][0] * R;
            }
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 2; i++) {
                tc[j][i][0] = (q + i) * 0.75f;
                tc[j][i][1] = j * 0.9f;
            }
        glMap2f(GL_MAP2_VERTEX_3, 0, 1, 3, 4, 0, 1, 12, 4, &ctl[0][0][0]);
        glMap2f(GL_MAP2_TEXTURE_COORD_2, 0, 1, 2, 2, 0, 1, 4, 2, &tc[0][0][0]);
        glEvalMesh2(GL_FILL, 0, 8, 0, 6);
    }
}

vec3 path_point(const vec3 *p, int n, float u)
{
    float f = clampf(u, 0, 1) * (n - 1);
    int i = (int)f;
    if (i >= n - 1)
        i = n - 2;
    float s = f - i;
    vec3 p0 = p[i > 0 ? i - 1 : 0], p1 = p[i], p2 = p[i + 1], p3 = p[i + 2 < n ? i + 2 : n - 1];
    float s2 = s * s, s3 = s2 * s;
    float a = -0.5f * s3 + s2 - 0.5f * s, b = 1.5f * s3 - 2.5f * s2 + 1;
    float c = -1.5f * s3 + 2 * s2 + 0.5f * s, d = 0.5f * s3 - 0.5f * s2;
    return v3(a * p0.x + b * p1.x + c * p2.x + d * p3.x,
              a * p0.y + b * p1.y + c * p2.y + d * p3.y,
              a * p0.z + b * p1.z + c * p2.z + d * p3.z);
}

/* ---- lights ------------------------------------------------------------- */

void light_point(GLenum l, vec3 pos, float w, float r, float g, float b, float lin, float quad)
{
    GLfloat p[4] = { pos.x, pos.y, pos.z, w };
    GLfloat d[4] = { r, g, b, 1 };
    GLfloat zero[4] = { 0, 0, 0, 1 };
    glLightfv(l, GL_POSITION, p);
    glLightfv(l, GL_DIFFUSE, d);
    glLightfv(l, GL_SPECULAR, d);
    glLightfv(l, GL_AMBIENT, zero);
    glLightf(l, GL_CONSTANT_ATTENUATION, 1);
    glLightf(l, GL_LINEAR_ATTENUATION, lin);
    glLightf(l, GL_QUADRATIC_ATTENUATION, quad);
    glLightf(l, GL_SPOT_CUTOFF, 180);
    glEnable(l);
}

void light_spot(GLenum l, vec3 dir, float cutoff, float exponent)
{
    GLfloat d[3] = { dir.x, dir.y, dir.z };
    glLightfv(l, GL_SPOT_DIRECTION, d);
    glLightf(l, GL_SPOT_CUTOFF, cutoff);
    glLightf(l, GL_SPOT_EXPONENT, exponent);
}

/* ---- 2D ------------------------------------------------------------------ */

void ortho_begin(int w, int h)
{
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT
                 | GL_VIEWPORT_BIT | GL_TEXTURE_BIT | GL_POLYGON_STIPPLE_BIT);
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_ALPHA_TEST);
    for (int i = 0; i < 6; i++)
        glDisable(GL_CLIP_PLANE0 + i);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void ortho_end(void)
{
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glPopAttrib();
}

void rect(float x, float y, float w, float h, float r, float g, float b, float a)
{
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

/* ---- the font: 5x7, the characters the demo writes ----------------------- */

static const char font_chars[] = " !%'()+,-./0123456789:?ABCDEFGHIJKLMNOPQRSTUVWXYZx*";
static const unsigned char font_rows[][7] = {
    { 0, 0, 0, 0, 0, 0, 0 },                                /* space */
    { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 },           /* ! */
    { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },           /* % */
    { 0x04, 0x04, 0x08, 0, 0, 0, 0 },                       /* ' */
    { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 },           /* ( */
    { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 },           /* ) */
    { 0, 0x04, 0x04, 0x1F, 0x04, 0x04, 0 },                 /* + */
    { 0, 0, 0, 0, 0x0C, 0x04, 0x08 },                       /* , */
    { 0, 0, 0, 0x1F, 0, 0, 0 },                             /* - */
    { 0, 0, 0, 0, 0, 0x0C, 0x0C },                          /* . */
    { 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 },           /* / */
    { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E },           /* 0 */
    { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },
    { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F },
    { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E },
    { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },
    { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
    { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },
    { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
    { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
    { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C },           /* 9 */
    { 0, 0x0C, 0x0C, 0, 0x0C, 0x0C, 0 },                    /* : */
    { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 },           /* ? */
    { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },           /* A */
    { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },
    { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
    { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C },
    { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F },
    { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },
    { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F },
    { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C },
    { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },
    { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },
    { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 },
    { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 },
    { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 },
    { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D },
    { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },
    { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E },
    { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A },
    { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },
    { 0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04 },
    { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },           /* Z */
    { 0, 0, 0x11, 0x0A, 0x04, 0x0A, 0x11 },                 /* x */
    { 0, 0x04, 0x15, 0x0E, 0x15, 0x04, 0 },                 /* * */
};

const unsigned char *font_glyph(int c)
{
    if (c >= 'a' && c <= 'z' && c != 'x')
        c -= 'a' - 'A';
    const char *p = c ? strchr(font_chars, c) : NULL;
    return font_rows[p ? p - font_chars : 0];
}

void text_blocks(float x, float y, float px, const char *s)
{
    glBegin(GL_QUADS);
    for (; *s; s++, x += 6 * px) {
        const unsigned char *g = font_glyph((unsigned char)*s);
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (g[row] & (0x10 >> col)) {
                    float bx = x + col * px, by = y + row * px;
                    glVertex2f(bx, by);
                    glVertex2f(bx + px, by);
                    glVertex2f(bx + px, by + px);
                    glVertex2f(bx, by + px);
                }
    }
    glEnd();
}

void glyph_quads(int c, float px)
{
    const unsigned char *g = font_glyph(c);
    glNormal3f(0, 0, 1);
    glBegin(GL_QUADS);
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
            if (g[row] & (0x10 >> col)) {
                float x = col * px, y = -row * px;
                glVertex2f(x, y - px);
                glVertex2f(x + px, y - px);
                glVertex2f(x + px, y);
                glVertex2f(x, y);
            }
    glEnd();
}

float text_width(const char *s, float px) { return (strlen(s) * 6 - 1) * px; }

void text_bitmap(int x, int y, const char *s)
{
    /* glBitmap draws upward from the raster position, bottom row first;
     * with ortho_begin's y-down projection, y+7 is the text's bottom. */
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glRasterPos2i(x, y + 7);
    for (; *s; s++) {
        const unsigned char *g = font_glyph((unsigned char)*s);
        GLubyte rows[7];
        for (int i = 0; i < 7; i++)
            rows[i] = (GLubyte)(g[6 - i] << 3);
        glBitmap(5, 7, 0, 0, 6, 0, rows);
    }
}

/* ---- PNG ----------------------------------------------------------------- */

static void put32(unsigned char *p, unsigned v)
{
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static int chunk(FILE *f, const char *type, const unsigned char *data, unsigned len)
{
    unsigned char hdr[8];
    put32(hdr, len);
    memcpy(hdr + 4, type, 4);
    unsigned long crc = crc32(0, hdr + 4, 4);
    crc = crc32(crc, data, len);
    unsigned char c[4];
    put32(c, (unsigned)crc);
    return fwrite(hdr, 1, 8, f) == 8 && fwrite(data, 1, len, f) == len && fwrite(c, 1, 4, f) == 4;
}

int png_save(const char *path, int w, int h)
{
    size_t stride = (size_t)w * 3 + 1;
    unsigned char *pix = malloc((size_t)w * h * 3), *raw = malloc(stride * h);
    uLongf zlen = compressBound(stride * h);
    unsigned char *z = malloc(zlen);
    int ok = 0;
    if (pix && raw && z) {
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix);
        for (int y = 0; y < h; y++) {           /* GL's rows go up, PNG's down */
            raw[y * stride] = 0;
            memcpy(raw + y * stride + 1, pix + (size_t)(h - 1 - y) * w * 3, (size_t)w * 3);
        }
        FILE *f = fopen(path, "wb");
        if (f && compress2(z, &zlen, raw, stride * h, 6) == Z_OK) {
            unsigned char ihdr[13];
            put32(ihdr, w);
            put32(ihdr + 4, h);
            ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
            ok = fwrite("\x89PNG\r\n\x1a\n", 1, 8, f) == 8
                && chunk(f, "IHDR", ihdr, 13) && chunk(f, "IDAT", z, (unsigned)zlen)
                && chunk(f, "IEND", NULL, 0);
        }
        if (f)
            ok = (fclose(f) == 0) && ok;
    }
    free(pix);
    free(raw);
    free(z);
    return ok ? 0 : -1;
}
