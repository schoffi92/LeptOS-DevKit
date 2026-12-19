/*
 * lgl.c - the Lua module "gl": OpenGL 1.1 and GLU for a Lua script, one
 * function per GL call (without the gl prefix), and GL's constants
 * (without GL_):
 *
 *   gl.Enable(gl.DEPTH_TEST)
 *   gl.Light(gl.LIGHT0, gl.POSITION, 0, 0, 1, 0)
 *   gl.Perspective(45, w / h, 0.1, 100)          -- GLU
 *   gl.Begin(gl.LINES) gl.Vertex(0, 0, 0) gl.Vertex(1, 0, 0) gl.End()
 *
 * Vectors are given as separate numbers; matrices as tables of 16
 * (column-major, as GL).
 */
#include <GL/gl.h>
#include <GL/glu.h>
#include <GL/lept.h>
#include "lua.h"
#include "lauxlib.h"
#include "meshview.h"

#define F(i) ((GLfloat)luaL_checknumber(L, i))
#define D(i) ((GLdouble)luaL_checknumber(L, i))
#define E(i) ((GLenum)luaL_checkinteger(L, i))
#define I(i) ((GLint)luaL_checkinteger(L, i))

/* Up to four numbers from argument `from` on, the rest as given. */
static void vec4(lua_State *L, int from, GLfloat v[4], GLfloat d3)
{
    v[0] = v[1] = v[2] = 0;
    v[3] = d3;
    int n = lua_gettop(L) - from + 1;
    for (int i = 0; i < n && i < 4; i++)
        v[i] = F(from + i);
}

static int g_Clear(lua_State *L) { glClear((GLbitfield)luaL_checkinteger(L, 1)); return 0; }
static int g_ClearColor(lua_State *L) { glClearColor(F(1), F(2), F(3), (GLfloat)luaL_optnumber(L, 4, 1)); return 0; }
static int g_Enable(lua_State *L) { glEnable(E(1)); return 0; }
static int g_Disable(lua_State *L) { glDisable(E(1)); return 0; }
static int g_IsEnabled(lua_State *L) { lua_pushboolean(L, glIsEnabled(E(1))); return 1; }
static int g_Viewport(lua_State *L) { glViewport(I(1), I(2), I(3), I(4)); return 0; }
static int g_Scissor(lua_State *L) { glScissor(I(1), I(2), I(3), I(4)); return 0; }
static int g_MatrixMode(lua_State *L) { glMatrixMode(E(1)); return 0; }
static int g_LoadIdentity(lua_State *L) { (void)L; glLoadIdentity(); return 0; }
static int g_PushMatrix(lua_State *L) { (void)L; glPushMatrix(); return 0; }
static int g_PopMatrix(lua_State *L) { (void)L; glPopMatrix(); return 0; }
static int g_Translate(lua_State *L) { glTranslatef(F(1), F(2), F(3)); return 0; }
static int g_Rotate(lua_State *L) { glRotatef(F(1), F(2), F(3), F(4)); return 0; }
static int g_Scale(lua_State *L) { glScalef(F(1), F(2), (GLfloat)luaL_optnumber(L, 3, 1)); return 0; }
static int g_Ortho(lua_State *L) { glOrtho(D(1), D(2), D(3), D(4), D(5), D(6)); return 0; }
static int g_Frustum(lua_State *L) { glFrustum(D(1), D(2), D(3), D(4), D(5), D(6)); return 0; }
static int g_Begin(lua_State *L) { glBegin(E(1)); return 0; }
static int g_End(lua_State *L) { (void)L; glEnd(); return 0; }
static int g_Vertex(lua_State *L)
{
    if (lua_gettop(L) >= 3)
        glVertex3f(F(1), F(2), F(3));
    else
        glVertex2f(F(1), F(2));
    return 0;
}
static int g_Normal(lua_State *L) { glNormal3f(F(1), F(2), F(3)); return 0; }
static int g_TexCoord(lua_State *L) { glTexCoord2f(F(1), F(2)); return 0; }
/* gl.Color(r, g, b [, a]) with 0..1, or gl.Color(0xRRGGBB [, a]) */
static int g_Color(lua_State *L)
{
    if (lua_gettop(L) <= 2 && lua_isinteger(L, 1)) {
        lua_Integer c = lua_tointeger(L, 1);
        glColor4f(((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f,
                  (GLfloat)luaL_optnumber(L, 2, 1));
    } else {
        glColor4f(F(1), F(2), F(3), (GLfloat)luaL_optnumber(L, 4, 1));
    }
    return 0;
}
static int g_LineWidth(lua_State *L) { glLineWidth(F(1)); return 0; }
static int g_PointSize(lua_State *L) { glPointSize(F(1)); return 0; }
static int g_PolygonMode(lua_State *L) { glPolygonMode(E(1), E(2)); return 0; }
static int g_PolygonOffset(lua_State *L) { glPolygonOffset(F(1), F(2)); return 0; }
static int g_ShadeModel(lua_State *L) { glShadeModel(E(1)); return 0; }
static int g_CullFace(lua_State *L) { glCullFace(E(1)); return 0; }
static int g_FrontFace(lua_State *L) { glFrontFace(E(1)); return 0; }
static int g_DepthFunc(lua_State *L) { glDepthFunc(E(1)); return 0; }
static int g_DepthMask(lua_State *L) { glDepthMask(lua_toboolean(L, 1) ? GL_TRUE : GL_FALSE); return 0; }
static int g_BlendFunc(lua_State *L) { glBlendFunc(E(1), E(2)); return 0; }
static int g_Hint(lua_State *L) { glHint(E(1), E(2)); return 0; }
static int g_ColorMaterial(lua_State *L) { glColorMaterial(E(1), E(2)); return 0; }
static int g_Light(lua_State *L)
{
    GLfloat v[4];
    vec4(L, 3, v, 1);
    glLightfv(E(1), E(2), v);
    return 0;
}
static int g_LightModel(lua_State *L)
{
    GLfloat v[4];
    vec4(L, 2, v, 1);
    glLightModelfv(E(1), v);
    return 0;
}
static int g_Material(lua_State *L)
{
    GLfloat v[4];
    vec4(L, 3, v, 1);
    glMaterialfv(E(1), E(2), v);
    return 0;
}
static int g_Fog(lua_State *L)
{
    GLfloat v[4];
    vec4(L, 2, v, 1);
    glFogfv(E(1), v);
    return 0;
}
static int g_GetError(lua_State *L) { lua_pushinteger(L, glGetError()); return 1; }
static int g_GetString(lua_State *L)
{
    const GLubyte *s = glGetString(E(1));
    lua_pushstring(L, s ? (const char *)s : "");
    return 1;
}

static void matrix_arg(lua_State *L, int i, GLfloat m[16])
{
    luaL_checktype(L, i, LUA_TTABLE);
    for (int k = 0; k < 16; k++) {
        lua_rawgeti(L, i, k + 1);
        m[k] = (GLfloat)luaL_checknumber(L, -1);
        lua_pop(L, 1);
    }
}
static int g_LoadMatrix(lua_State *L) { GLfloat m[16]; matrix_arg(L, 1, m); glLoadMatrixf(m); return 0; }
static int g_MultMatrix(lua_State *L) { GLfloat m[16]; matrix_arg(L, 1, m); glMultMatrixf(m); return 0; }

/* GLU */
static int g_Perspective(lua_State *L) { gluPerspective(D(1), D(2), D(3), D(4)); return 0; }
static int g_LookAt(lua_State *L)
{
    gluLookAt(D(1), D(2), D(3), D(4), D(5), D(6), D(7), D(8), D(9));
    return 0;
}
static int g_Ortho2D(lua_State *L) { gluOrtho2D(D(1), D(2), D(3), D(4)); return 0; }
/* gl.Project(x, y, z): where the point lands in the viewport, with the
   matrices now set: winx, winy (from the bottom, as GL), depth. */
static int g_Project(lua_State *L)
{
    GLdouble mv[16], pr[16], wx, wy, wz;
    GLint vp[4];
    glGetDoublev(GL_MODELVIEW_MATRIX, mv);
    glGetDoublev(GL_PROJECTION_MATRIX, pr);
    glGetIntegerv(GL_VIEWPORT, vp);
    if (!gluProject(D(1), D(2), D(3), mv, pr, vp, &wx, &wy, &wz))
        return 0;
    lua_pushnumber(L, wx);
    lua_pushnumber(L, wy);
    lua_pushnumber(L, wz);
    return 3;
}

#define C(x) { #x, GL_##x }
static const struct { const char *name; lua_Integer value; } constants[] = {
    C(COLOR_BUFFER_BIT), C(DEPTH_BUFFER_BIT), C(STENCIL_BUFFER_BIT),
    C(POINTS), C(LINES), C(LINE_LOOP), C(LINE_STRIP), C(TRIANGLES), C(TRIANGLE_STRIP),
    C(TRIANGLE_FAN), C(QUADS), C(QUAD_STRIP), C(POLYGON),
    C(MODELVIEW), C(PROJECTION), C(TEXTURE),
    C(DEPTH_TEST), C(LIGHTING), C(LIGHT0), C(LIGHT1), C(LIGHT2), C(LIGHT3), C(NORMALIZE),
    C(COLOR_MATERIAL), C(CULL_FACE), C(BLEND), C(FOG), C(TEXTURE_2D), C(ALPHA_TEST),
    C(SCISSOR_TEST), C(POLYGON_OFFSET_FILL), C(POLYGON_OFFSET_LINE), C(LINE_SMOOTH),
    C(LINE_STIPPLE),
    C(FRONT), C(BACK), C(FRONT_AND_BACK), C(CW), C(CCW),
    C(POINT), C(LINE), C(FILL), C(FLAT), C(SMOOTH),
    C(AMBIENT), C(DIFFUSE), C(SPECULAR), C(POSITION), C(EMISSION), C(SHININESS),
    C(AMBIENT_AND_DIFFUSE), C(SPOT_DIRECTION), C(SPOT_EXPONENT), C(SPOT_CUTOFF),
    C(CONSTANT_ATTENUATION), C(LINEAR_ATTENUATION), C(QUADRATIC_ATTENUATION),
    C(LIGHT_MODEL_AMBIENT), C(LIGHT_MODEL_TWO_SIDE), C(LIGHT_MODEL_LOCAL_VIEWER),
    C(LESS), C(LEQUAL), C(EQUAL), C(GREATER), C(ALWAYS), C(NEVER),
    C(ZERO), C(ONE), C(SRC_ALPHA), C(ONE_MINUS_SRC_ALPHA), C(DST_COLOR),
    C(FOG_MODE), C(FOG_DENSITY), C(FOG_START), C(FOG_END), C(FOG_COLOR), C(EXP), C(EXP2),
    C(LINEAR), C(NEAREST), C(PERSPECTIVE_CORRECTION_HINT), C(FASTEST), C(NICEST),
    C(VENDOR), C(RENDERER), C(VERSION), C(EXTENSIONS), C(NO_ERROR),
};

/* Each function runs through this: GL with no context would crash, so
   it is a Lua error instead. The real function is the upvalue. */
static int guarded(lua_State *L)
{
    if (!lglGetCurrentContext())
        return luaL_error(L, "no GL context: call win.open first");
    return lua_tocfunction(L, lua_upvalueindex(1))(L);
}

int luaopen_gl(lua_State *L)
{
    static const luaL_Reg funcs[] = {
#define R(x) { #x, g_##x }
        R(Clear), R(ClearColor), R(Enable), R(Disable), R(IsEnabled), R(Viewport), R(Scissor),
        R(MatrixMode), R(LoadIdentity), R(PushMatrix), R(PopMatrix), R(Translate), R(Rotate),
        R(Scale), R(Ortho), R(Frustum), R(Begin), R(End), R(Vertex), R(Normal), R(TexCoord),
        R(Color), R(LineWidth), R(PointSize), R(PolygonMode), R(PolygonOffset), R(ShadeModel),
        R(CullFace), R(FrontFace), R(DepthFunc), R(DepthMask), R(BlendFunc), R(Hint),
        R(ColorMaterial), R(Light), R(LightModel), R(Material), R(Fog), R(GetError),
        R(GetString), R(LoadMatrix), R(MultMatrix), R(Perspective), R(LookAt), R(Ortho2D),
        R(Project),
#undef R
        { NULL, NULL },
    };
    lua_newtable(L);
    for (const luaL_Reg *f = funcs; f->name; f++) {
        lua_pushcfunction(L, f->func);
        lua_pushcclosure(L, guarded, 1);
        lua_setfield(L, -2, f->name);
    }
    for (size_t i = 0; i < sizeof constants / sizeof constants[0]; i++) {
        lua_pushinteger(L, constants[i].value);
        lua_setfield(L, -2, constants[i].name);
    }
    return 1;
}
