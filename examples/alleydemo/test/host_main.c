/*
 * host_main.c - the demo drawn by Mesa on Linux (or WSL) with no window:
 * an EGL context without a surface, rendering into a framebuffer object.
 * It writes frames as PNGs, to look at the levels while writing them and
 * to compare with LeptOS's pictures (alleydemo -shots), and times them.
 *
 *   host_alleydemo DIR [W H [SECONDS...]]   frames at these seconds of the
 *                                           120 (default: 5 15 25 of each)
 *   host_alleydemo -bench [W H]             each level for 30 s of demo
 *                                           time at 30 frames a second
 *
 * Run with LIBGL_ALWAYS_SOFTWARE=1 (llvmpipe), as test/run_host_tests.sh
 * does: WSL's GPU driver crashes without a window.
 */
#define GL_GLEXT_PROTOTYPES
#include "../demo.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static int context(int w, int h)
{
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gpd ? gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL)
                       : EGL_NO_DISPLAY;
    if (d == EGL_NO_DISPLAY || !eglInitialize(d, NULL, NULL) || !eglBindAPI(EGL_OPENGL_API))
        return -1;
    EGLContext c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, NULL);
    if (c == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c))
        return -1;
    GLuint fb, rb[2];
    glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glGenRenderbuffers(2, rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[0]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
    glBindRenderbuffer(GL_RENDERBUFFER, rb[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? 0 : -1;
}

int main(int argc, char **argv)
{
    int bench = argc > 1 && !strcmp(argv[1], "-bench");
    if (argc < 2) {
        fprintf(stderr, "usage: host_alleydemo DIR [W H [SECONDS...]] | -bench [W H]\n");
        return 2;
    }
    int w = argc > 3 ? atoi(argv[2]) : 640, h = argc > 3 ? atoi(argv[3]) : 360;
    if (context(w, h) != 0) {
        fprintf(stderr, "host_alleydemo: no EGL context (try LIBGL_ALWAYS_SOFTWARE=1)\n");
        return 1;
    }
    printf("%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));

    if (bench) {
        for (int lv = 0; lv < demo_levels(); lv++) {
            double t0 = now();
            int n = 0;
            for (double t = 0; t < LEVEL_SECONDS; t += 1.0 / 30, n++)
                demo_draw(lv * LEVEL_SECONDS + t, w, h, NULL);
            glFinish();
            printf("%-12s %4d frames  %6.1f frames a second\n", demo_level_name(lv), n,
                   n / (now() - t0));
        }
    } else {
        double defaults[] = { 5, 15, 25, 35, 45, 55, 65, 75, 85, 95, 105, 115 };
        int n = argc > 4 ? argc - 4 : 12;
        for (int i = 0; i < n; i++) {
            double t = argc > 4 ? atof(argv[4 + i]) : defaults[i];
            for (double u = t - 0.2; u < t; u += 1.0 / 30)
                demo_draw(u, w, h, NULL);
            demo_draw(t, w, h, NULL);
            GLenum e = glGetError();
            if (e)
                printf("GL error 0x%x at %.2f\n", e, t);
            char path[512];
            snprintf(path, sizeof path, "%s/alley-%05.1f.png", argv[1], t);
            if (png_save(path, w, h) != 0) {
                fprintf(stderr, "host_alleydemo: cannot write %s\n", path);
                return 1;
            }
            printf("%s\n", path);
        }
    }
    demo_shutdown();
    return 0;
}
