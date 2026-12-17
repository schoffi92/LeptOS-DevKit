/*
 * dlfcn.h - load shared libraries while running (posix/dlfcn.c).
 *
 * Only in a dynamically linked program: the dynamic loader does the work
 * (lib/ldso_api.h). In a static one, dlopen fails and dlerror says why.
 *
 *   void *h = dlopen("libz.so.1", RTLD_NOW);       (a name: from /lib)
 *   const char *(*v)(void) = (const char *(*)(void))dlsym(h, "zlibVersion");
 *
 * Every binding is done at once (RTLD_LAZY works as RTLD_NOW), every
 * library's symbols are visible to the ones loaded after it
 * (RTLD_LOCAL works as RTLD_GLOBAL), and nothing is unloaded: dlclose
 * only says the handle is no longer needed.
 */
#ifndef _DLFCN_H
#define _DLFCN_H

#ifdef __cplusplus
extern "C" {
#endif

#define RTLD_LAZY   0x001
#define RTLD_NOW    0x002
#define RTLD_GLOBAL 0x100
#define RTLD_LOCAL  0
#define RTLD_DEFAULT ((void *)0)

void *dlopen(const char *file, int flags);
void *dlsym(void *handle, const char *name);
int dlclose(void *handle);
char *dlerror(void);

#ifdef __cplusplus
}
#endif

#endif
