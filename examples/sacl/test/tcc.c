/* SPDX-License-Identifier: GPL-2.0-only
 * tcc.c - for run_tinycc_tests.sh: LeptOS's leptos-cc, as far as
 * build-leptos.sh needs it, on LeptOS's libtcc.so. (The devkit has the
 * library but not the program.) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libtcc.h>
const size_t posix_stack_size = 4 << 20;
static void say(void *u, const char *m) { (void)u; printf("%s\n", m); }
int main(int c, char **v)
{
    int type = TCC_OUTPUT_EXE, bad = 0; const char *out = "a.out";
    TCCState *s = tcc_new(); tcc_set_error_func(s, 0, say);
    for (int i = 1; i < c; i++) if (!strcmp(v[i], "-c")) type = TCC_OUTPUT_OBJ; else if (!strcmp(v[i], "-shared")) type = TCC_OUTPUT_DLL;
    for (int i = 1; i < c; i++) if (v[i][0] == '-' && v[i][1] != 'o' && v[i][1] != 'l' && strcmp(v[i], "-c") && strcmp(v[i], "-shared")) tcc_set_options(s, v[i]);
    tcc_set_output_type(s, type);
    for (int i = 1; i < c; i++) {
        if (!strcmp(v[i], "-o")) out = v[++i];
        else if (!strcmp(v[i], "-lm")) continue;       /* in libc, as leptos-cc has it */
        else if (!strncmp(v[i], "-l", 2)) bad |= tcc_add_library(s, v[i] + 2) < 0;
        else if (v[i][0] != '-') bad |= tcc_add_file(s, v[i]) < 0;
        if (bad) break;
    }
    if (!bad) bad = tcc_output_file(s, out) < 0;
    printf("%s: %s\n", out, bad ? "FAILED" : "ok"); tcc_delete(s); return bad;
}
