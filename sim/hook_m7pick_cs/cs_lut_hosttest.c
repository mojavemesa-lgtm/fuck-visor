/* cs_lut_hosttest.c - host test of SlayMedia's fms_block_pa discriminator (C model of their ARM asm, MIT, (c) 2026 LAP87, from
 * sdr/fm_sin_stream.h) + our LUT (cs_lut.h) against a direct atan2 reference of OUR demod (hook_m7pick_ov/s2_fm_disc_fast2.h:75-81:
 * lo half-word = I, hi = Q, cr = prev.i*cur.q - prev.q*cur.i, dt = dot, counts = 64*atan2(cr,dt)).
 * Questions: (a) what does q output (phase of what)? (b) lane: word0 vs word1 of each 8-byte pair.
 * Build: gcc -O2 -Wall -o cs_lut_hosttest cs_lut_hosttest.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include "cs_lut.h"
#define SMUSDX(a,b) ((int32_t)(int16_t)(a) * (int32_t)(int16_t)((b) >> 16) - (int32_t)(int16_t)((a) >> 16) * (int32_t)(int16_t)(b))   /* a.lo*b.hi - a.hi*b.lo */
#define SMUAD(a,b)  ((int32_t)(int16_t)(a) * (int32_t)(int16_t)(b) + (int32_t)(int16_t)((a) >> 16) * (int32_t)(int16_t)((b) >> 16))
/* one fms_block_pa output from three consecutive samples (their asm lines: c, d, |c|+d, shifts, 127*c, sdiv) */
static int8_t pa_out(uint32_t a, uint32_t b, uint32_t c, uint32_t sh)
{
    int32_t cc = SMUSDX(a, b) + SMUSDX(b, c);
    int32_t d = SMUAD(a, b) + SMUAD(b, c); if (d < 0) d = 0;       /* bic: d = max(d,0) */
    uint32_t ac = (uint32_t)(cc < 0 ? -cc : cc) + (uint32_t)d;
    int32_t den = (int32_t)(ac >> sh) + 1;                          /* lsr, +1 */
    int32_t num = (cc >> sh) * 127;                                 /* asr, rsb r5,r5,r5 lsl 7 = 127*x */
    return (int8_t)(num / den);                                     /* sdiv truncates toward 0 */
}
/* C model of fms_block_pa for lane L (0 = word0 of each pair as in their asm, 1 = word1): 8 words per quad, 2 outputs per quad */
static void fms_block_pa_c(const uint32_t *src, uint32_t quads, int8_t *dst, uint32_t *state, int lane)
{
    uint32_t prev = state[0], sh = state[1];
    for (uint32_t k = 0; k < quads; k++, src += 8) {
        uint32_t x0 = src[0 + lane], x1 = src[2 + lane], x2 = src[4 + lane], x3 = src[6 + lane];
        *dst++ = pa_out(prev, x0, x1, sh);       /* (r3,r4)(r4,r6) */
        *dst++ = pa_out(x1, x2, x3, sh);         /* (r6,r8)(r8,r10) */
        prev = x3;                               /* mov r3,r10 */
    }
    state[0] = prev;
}
static uint32_t pa_shift(uint32_t e) { uint32_t m = 31u - (uint32_t)__builtin_clz(e | 1u); return (m + 1u > 13u) ? m + 1u - 13u : 0u; }
static uint32_t rs = 12345; static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static double gauss(void) { double s = 0; for (int i = 0; i < 12; i++) s += (rnd() & 0xffff) / 65536.0; return s - 6.0; }
int main(void)
{
    int fails = 0;
    const char *names[2] = { "even(word0)", "odd(word1)" };
    for (int lane = 0; lane < 2; lane++) for (int amp = 0; amp < 3; amp++) {
        double A = amp == 0 ? 20000 : amp == 1 ? 3000 : 400;   /* strong / medium / weak signal, int16 peak */
        double SNRN = A / 30.0;                                   /* noise sigma: SNR ~ 56 dB-ish... modest */
        const uint32_t QUADS = 4096, NS = QUADS * 4;
        uint32_t *ring = calloc((size_t)QUADS * 8, 4);
        double *ph = malloc(NS * sizeof(double)); uint32_t *x = malloc(NS * 4);
        double phase = 0, f = 0;
        for (uint32_t n = 0; n < NS; n++) {
            double step = 1.0 * sin(2 * M_PI * n / 3000.0) + 0.4 * sin(2 * M_PI * n / 211.0);   /* rad per sample, |step| < 1.4 */
            phase += step; ph[n] = step;
            int32_t i = (int32_t)lrint(A * cos(phase) + SNRN * gauss()), q = (int32_t)lrint(A * sin(phase) + SNRN * gauss());
            x[n] = (uint32_t)(uint16_t)i | ((uint32_t)(uint16_t)q << 16);
        }
        (void)f;
        for (uint32_t n = 0; n < NS; n++) { ring[2 * n + lane] = x[n]; ring[2 * n + (1 - lane)] = 0xdeadbeefu; }   /* other lane = other antenna junk */
        /* our reference: 64*atan2 per input sample, counts */
        int8_t *ours = malloc(NS);
        for (uint32_t n = 0; n < NS; n++) {
            uint32_t pv = n ? x[n - 1] : x[0], cu = x[n];
            ours[n] = (int8_t)lrint(64.0 * atan2((double)SMUSDX(pv, cu), (double)SMUAD(pv, cu)));
        }
        /* their discriminator in blocks of 256 quads with per-block shift from mean |x|^2 (fms_pa_shift on E) */
        int8_t *q = malloc(QUADS * 2); uint32_t st[2] = { x[0], 0 };
        for (uint32_t k = 0; k < QUADS; k += 256) {
            double e = 0; for (uint32_t j = 0; j < 256 * 4; j++) { int16_t i = (int16_t)x[k * 4 + j], qq = (int16_t)(x[k * 4 + j] >> 16); e += (double)i * i + (double)qq * qq; }
            st[1] = pa_shift((uint32_t)(e / (256 * 4)));
            fms_block_pa_c(ring + (size_t)k * 8, 256, q + k * 2, st, lane);
        }
        double se = 0, mx = 0, se2 = 0, sew = 0; uint32_t cnt = 0;
        int8_t *qw = malloc(QUADS * 2); uint32_t stw[2] = { x[0], 0 };   /* control: read the OTHER lane than the signal's */
        for (uint32_t k = 0; k < QUADS; k += 256) { stw[1] = 0; fms_block_pa_c(ring + (size_t)k * 8, 256, qw + k * 2, stw, 1 - lane); }
        for (uint32_t o = 8; o < QUADS * 2; o++) {      /* skip first outputs (prev state) */
            /* output o covers input samples 2o-1, 2o  (o even: (prev,x0,x1) -> x1 step = samples 4k, 4k+1) -> ideal = mean of our two per-sample counts */
            uint32_t n1 = (o & 1) ? (o / 2) * 4 + 2 : (o / 2) * 4;      /* first of the two samples whose steps are summed */
            double ref = 0.5 * (ours[n1] + ours[n1 + 1]);
            double got = cs_lut[q[o] + 127];
            double e2 = 2 * got - ref; se2 += e2 * e2;           /* control: the 'phase = 2*theta' reading */
            double ew = cs_lut[qw[o] + 127] - ref; sew += ew * ew;
            double e = got - ref; se += e * e; if (fabs(e) > mx) mx = fabs(e); cnt++;
        }
        double rms = sqrt(se / cnt);
        int ok = rms < 1.5 && mx < 8.0;       /* bounds: <=1.5 counts rms = 0.023 rad (noise-limited at weak amp), worst 8 counts = 0.125 rad */
        printf("%s lane %-11s amp %5.0f: LUT vs atan2 rms %.2f counts (%.4f rad) max %.1f counts\n", ok ? "PASS" : "FAIL", names[lane], A, rms, rms / 64, mx);
        if (!ok) fails++;
        double r2 = sqrt(se2 / cnt), rw = sqrt(sew / cnt);
        int ok2 = r2 > 10.0 && rw > 10.0;     /* controls must be clearly wrong, else the test is blind */
        printf("%s   control: 2*theta reading rms %.1f counts, wrong-lane read rms %.1f counts (both must be > 10)\n", ok2 ? "PASS" : "FAIL", r2, rw);
        if (!ok2) fails++;
        free(qw);
        free(ring); free(ph); free(x); free(ours); free(q);
    }
    printf("%s\n", fails ? "RESULT: FAIL" : "RESULT: PASS");
    return fails != 0;
}
