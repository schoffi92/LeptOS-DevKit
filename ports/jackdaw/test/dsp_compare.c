/* dsp_compare.c - the filters and the FFT of leptos.patch (its own complex
 * numbers) against the original's: run_host_tests.sh. */
#include <complex.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsp_utils.h"
#include "iir.h"
#define N 1024
typedef double complex C;      /* the same in memory as the patch's struct */
int iir_set_coeffs_lowpass(IIRFilter *, double);        /* not in iir.h */
int iir_set_coeffs_highpass(IIRFilter *, double);
int iir_set_coeffs_highshelf_double_butterworth(IIRFilter *, IIRFilter *, double, double);
static void *lib[2];
static int bad, checks;
static void check(const char *what, const double *a, const double *b, int n) {
    double worst = 0;
    for (int i = 0; i < n; i++) {
        double d = fabs(a[i] - b[i]) / (fabs(a[i]) > 1 ? fabs(a[i]) : 1);
        if (!(d <= worst)) worst = d;
    }
    checks++;
    if (!(worst < 1e-9)) { bad++; printf("FAIL %s: %g\n", what, worst); }
}
#define F(i, name) ((__typeof__(&name))dlsym(lib[i], #name))
int main(int argc, char **argv) {
    static double in[N], r[2][2 * N], back[2][2 * N]; static float inf[N];
    if (argc != 3) return 2;
    for (int i = 0; i < 2; i++) if (!(lib[i] = dlopen(argv[i + 1], RTLD_LAZY))) { puts(dlerror()); return 2; }
    for (int i = 0; i < N; i++) inf[i] = in[i] = sin(i * .37) + rand() / (double)RAND_MAX;
    for (int i = 0; i < 2; i++) F(i, init_dsp)();
    for (int i = 0; i < 2; i++) { F(i, FFT)(in, (C *)r[i], N); F(i, IFFT)((C *)r[i], (C *)back[i], N); }
    check("FFT", r[0], r[1], 2 * N); check("IFFT", back[0], back[1], 2 * N);
    for (int i = 0; i < 2; i++) { F(i, FFTf)(inf, (C *)r[i], N); F(i, get_magnitude)((C *)r[i], back[i], N); }
    check("FFTf", r[0], r[1], 2 * N); check("magnitude", back[0], back[1], N);
    for (double freq = .002; freq < .95; freq *= 1.3) for (double amp = .1; amp < 9; amp *= 1.7) for (int kind = 0; kind < 8; kind++) {
        static double out[2][300], coef[2][10]; char name[80];
        for (int i = 0; i < 2; i++) {
            IIRFilter f = {0}, g = {0};
            F(i, iir_init)(&f, 2, 2); F(i, iir_init)(&g, 2, 2);
            switch (kind) {
            case 0: F(i, iir_set_coeffs_lowpass)(&f, freq); break;
            case 1: F(i, iir_set_coeffs_highpass)(&f, freq); break;
            case 2: F(i, iir_set_coeffs_lowshelf)(&f, freq, amp); break;
            case 3: F(i, iir_set_coeffs_highshelf)(&f, freq, amp); break;
            case 4: F(i, iir_set_coeffs_lowpass_chebyshev)(&f, freq, amp); break;
            case 5: F(i, iir_set_coeffs_peaknotch)(&f, freq, amp, .1, NULL); break;
            case 6: F(i, iir_set_coeffs_highshelf_double)(&f, &g, freq, amp); break;
            case 7: F(i, iir_set_coeffs_highshelf_double_butterworth)(&f, &g, freq, amp); break;
            }
            memcpy(coef[i], f.A, 24); memcpy(coef[i] + 3, f.B, 16); memcpy(coef[i] + 5, g.A, 24); memcpy(coef[i] + 8, g.B, 16);
            for (int k = 0; k < 300; k++) out[i][k] = F(i, iir_sample)(&f, in[k], 0);
        }
        snprintf(name, sizeof name, "filter %d, freq %g, amp %g", kind, freq, amp);
        check(name, coef[0], coef[1], 10); check(name, out[0], out[1], 300);
    }
    printf("%d comparisons, %d bad\n", checks, bad);
    return bad != 0;
}
