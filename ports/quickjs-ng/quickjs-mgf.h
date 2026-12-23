/*
 * quickjs-mgf.h - LeptOS's MGF widgets for QuickJS-ng: the "qjs:mgf" module
 * (quickjs-mgf.c, mgf.md).
 */
#ifndef QUICKJS_MGF_H
#define QUICKJS_MGF_H

#include "quickjs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Register the module under module_name ("qjs:mgf" in qjs). Named so that
   qjsc -M qjs:mgf,mgf finds it. One context only: MGF has one thread. */
JSModuleDef *js_init_module_mgf(JSContext *ctx, const char *module_name);

#ifdef __cplusplus
}
#endif

#endif
