/*
 * demo.h - Alley Demo: a walk down an alley in four looks, 30 seconds
 * each, drawn with OpenGL 1.1 (LeptOS's, in software). Everything is made
 * in code: no image or model files.
 *
 *   noir.c     a city alley at night after the rain: sodium lamps, a wet street
 *   retro.c    a dusk-lit alley in the style of a 2000s console game
 *   wonder.c   a fairy-tale wonderland, where the alley comes alive
 *   lane.c     an overgrown lane in late sun, into a clearing with a fountain
 *
 * A level is a pure function of its time: the same t draws the same
 * picture, so a benchmark or a screenshot is the same on every run.
 */
#ifndef ALLEYDEMO_H
#define ALLEYDEMO_H

#include <GL/gl.h>
#include <GL/glu.h>

#define LEVEL_SECONDS 30.0

struct level {
    const char *name;               /* shown on its title card */
    const char *tagline;
    void (*init)(void);             /* textures, display lists */
    void (*draw)(double t, int w, int h);   /* 0 <= t < LEVEL_SECONDS */
    void (*done)(void);             /* frees what init made */
};

extern const struct level level_noir, level_retro, level_wonder, level_lane;

/* ---- demo.c: the levels in turn, the title cards, fades and the HUD ---- */
int demo_levels(void);
const char *demo_level_name(int i);
/* Draws the demo at time t (seconds from its start; it loops). hud, if not
 * NULL, is written in the corner (frames a second). */
void demo_draw(double t, int w, int h, const char *hud);
void demo_shutdown(void);

/* ---- util.c ---- */
/* The state every level starts from: depth test on, everything else
 * (lighting, lights, fog, textures, blending, stencil, clip planes,
 * texgen, culling) off, matrices identity, colour white. */
void reset_state(void);

typedef struct { float x, y, z; } vec3;

static inline vec3 v3(float x, float y, float z) { vec3 v = { x, y, z }; return v; }
vec3 v3_add(vec3 a, vec3 b);
vec3 v3_sub(vec3 a, vec3 b);
vec3 v3_scale(vec3 a, float s);
vec3 v3_cross(vec3 a, vec3 b);
vec3 v3_norm(vec3 a);
float clampf(float x, float lo, float hi);
float smooth01(float x);            /* smoothstep of x, clamped to 0..1 */

/* Hashes and noise. Noise is tileable over `period` lattice cells at its
 * base frequency (0: no tiling). */
unsigned hash32(unsigned x);
float hashf(unsigned x);            /* 0 <= result < 1 */
float vnoise(float x, float y, int period, unsigned seed);
float fbm(float x, float y, int octaves, int period, unsigned seed);

/* A picture being made, RGBA. */
struct img { int w, h; unsigned char *p; };
struct img img_new(int w, int h);
void img_set(struct img *im, int x, int y, float r, float g, float b, float a);
void img_blend(struct img *im, int x, int y, float r, float g, float b, float a);
void img_free(struct img *im);

#define TEX_MIPMAP  1               /* gluBuild2DMipmaps, trilinear */
#define TEX_CLAMP   2               /* GL_CLAMP, else GL_REPEAT */
#define TEX_NEAREST 4               /* GL_NEAREST: the retro look */
GLuint tex_from(struct img *im, int flags);     /* uploads, frees im */
GLuint tex_soft(void);              /* a white disc, soft-edged alpha */

/* Geometry, with normals and texture coordinates. */
/* A quad from p along a (s) and b (t), in nu x nv cells (vertex lighting
 * needs the vertices), its texture repeated ts x tt times. */
void quad_grid(vec3 p, vec3 a, vec3 b, int nu, int nv, float ts, float tt);
/* An axis-aligned box; texture coordinates in units of tscale. */
void box(float x0, float y0, float z0, float x1, float y1, float z1, float tscale);
GLUquadric *quadric(void);          /* smooth normals, texture coordinates */
/* The camera's right and up, for sprites facing it (from the modelview). */
void camera_axes(vec3 *right, vec3 *up);
void billboard(vec3 c, vec3 right, vec3 up, float sx, float sy);

/* A mushroom cap of radius R and height H: four bicubic patches with
 * texture coordinates. The caller enables GL_MAP2_VERTEX_3,
 * GL_MAP2_TEXTURE_COORD_2 and GL_AUTO_NORMAL and sets glMapGrid2f(8,..,6,..). */
void mushroom_cap(float R, float H);

/* A path through control points (Catmull-Rom), u from 0 to 1. */
vec3 path_point(const vec3 *pts, int n, float u);

/* Lights: position w=0 is a direction. cutoff 180: no spot. */
void light_point(GLenum l, vec3 pos, float w, float r, float g, float b,
                 float lin, float quad);
void light_spot(GLenum l, vec3 dir, float cutoff, float exponent);

/* 2D on top: window pixels, (0,0) at the top left. */
void ortho_begin(int w, int h);
void ortho_end(void);
void rect(float x, float y, float w, float h, float r, float g, float b, float a);
/* Text in the demo's 5x7 font: as blocks of px pixels (titles), or with
 * glBitmap (the small HUD). */
void text_blocks(float x, float y, float px, const char *s);
float text_width(const char *s, float px);
void text_bitmap(int x, int y, const char *s);
const unsigned char *font_glyph(int c);     /* 7 rows of 5 bits, top first */
/* One character as quads in the xy plane (normal +z): its top left at the
 * origin, rows going down (-y), each cell px square. */
void glyph_quads(int c, float px);

/* A PNG of the colour buffer (w x h, from glReadPixels). 0 on success. */
int png_save(const char *path, int w, int h);

#endif
