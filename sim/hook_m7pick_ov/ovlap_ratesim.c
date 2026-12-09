/* ovlap_ratesim.c - live-shaped timing model for the overlap arm rule (fix round 2, 2026-12-09). Host only.
 * Live numbers it is shaped on (research/m7-overlap-design-1209.md): reader field = 33.5 ms (demod 16.8 M + usb 4.2 M cycles
 * at ~625 MHz), reader range = ring bytes [skip, len) with skip_pairs 82,944 (0x1e0000 B ring), writer = 1 ring per 16.0 ms
 * from byte 0, live overrun share 0.9 % at the current rule (R_est <= 13.125 ms), live armed share 93 % of requests.
 * Model: ~40 chunks of 4096 samples; chunk time = base * lognormal(sigma) + rare slow event (USB stall) with exponential
 * length. The tail (event rate p, mean m) is NOT known, so for each tail shape it is calibrated until the CURRENT rule gives
 * 0.9 % overruns, then the candidate limits are scored with that same tail. Output: overrun %, mean arm point, mean wait of
 * the next request for the armed capture (= cycle loss), armed %.
 * Build: gcc -O2 -Wall -o ovlap_ratesim ovlap_ratesim.c -lm ; run ./ovlap_ratesim */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "s2_ovlap.h"
#define LEN 0x1e0000u                 /* ring bytes: 245,760 pairs * 8 */
#define SKIPB (82944u * 8u)           /* live skip_pairs * 8 bytes */
#define NCH 40                        /* chunks per field (4096-sample sub-chunks, 162,816 samples) */
#define T_FIELD_US 33500.0            /* mean reader time per field, live */
static unsigned long long rs = 0x9e3779b97f4a7c15ull;
static double ur(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return ((rs >> 11) + 0.5) / 9007199254740992.0; }
static double nr(void) { return sqrt(-2.0 * log(ur())) * cos(6.283185307179586 * ur()); }
/* same inequality as ov_arm_ok with a free limit lim_us (current rule: lim = 15000 * 7/8 = 13125) */
static int arm_lim(uint32_t rd, uint32_t len, uint32_t el, double lim_us)
{ if (len == 0u || rd >= len || el < 1000u || rd < len / 4u) return 0; return (double)(len - rd) * el <= lim_us * rd; }
struct res { double over, armed, wait, armat; };
static struct res run(double lim_us, double sigma, double p, double m, int n)
{
    unsigned ov = 0, ar = 0; double wsum = 0, asum = 0;
    for (int k = 0; k < n; k++) {
        double base = T_FIELD_US / NCH * (0.85 + 0.3 * ur());           /* per-field pace 0.85..1.15 */
        double t = 0, tarm = -1; uint32_t rdrel = 0; int over = 0;
        double chunk_b = (double)(LEN - SKIPB) / NCH;
        for (int i = 0; i < NCH; i++) {
            double d = base * exp(sigma * nr() - sigma * sigma / 2);
            if (ur() < p) d += -m * log(ur());                          /* rare USB stall */
            uint32_t a_abs = SKIPB + (uint32_t)(chunk_b * i);          /* chunk start byte (absolute) */
            if (tarm >= 0) { double w = (double)LEN * (t - tarm) / OV_T_CAP_US; if (w > a_abs) over = 1; }   /* ov_chunk_clean: W <= chunk start */
            t += d; rdrel = (uint32_t)(chunk_b * (i + 1));
            if (tarm < 0 && arm_lim(rdrel, LEN - SKIPB, (uint32_t)t, lim_us)) tarm = t;
        }
        if (tarm >= 0) { ar++; asum += tarm; double done = tarm + OV_T_CAP_US; wsum += done > t ? done - t : 0; ov += over; }
    }
    struct res r = { 100.0 * ov / (ar ? ar : 1), 100.0 * ar / n, ar ? wsum / ar : 0, ar ? asum / ar : 0 }; return r;
}
int main(void)
{
    /* equivalence: arm_lim(13125) == ov_arm_ok on random inputs (so the sim scores the real rule) */
    unsigned bad = 0; for (int i = 0; i < 200000; i++) { uint32_t rd = (uint32_t)(ur() * LEN), el = (uint32_t)(ur() * 40000); bad += arm_lim(rd, LEN, el, 13125.0) != ov_arm_ok(rd, LEN, el); }
    printf("rule equivalence mismatches (must be ~0, float edge only): %u of 200000\n", bad);
    int ok = bad < 50;
    double lims[] = { 11000.0, 12000.0, 13125.0, 14000.0, 15000.0 };
    double sig[] = { 0.15, 0.30 }, pp[] = { 0.02, 0.05 };
    for (int s = 0; s < 2; s++) for (int q = 0; q < 2; q++) {
        /* calibrate the stall length m so that the CURRENT rule gives 0.9 % overruns */
        double lo = 0.01, hi = 30000, m = 1000; struct res r;
        for (int it = 0; it < 30; it++) { m = sqrt(lo * hi); r = run(13125.0, sig[s], pp[q], m, 20000); if (r.over < 0.9) lo = m; else hi = m; }
        printf("tail sigma %.2f stall p %.2f mean stall %.0f us (calibrated: current rule overrun %.2f %%)\n", sig[s], pp[q], m, r.over);
        for (int l = 0; l < 5; l++) { r = run(lims[l], sig[s], pp[q], m, 60000);
            /* delivered fields/s = (1 - overrun) / cycle, cycle = reader 33.5 ms + wait for DMA + 9.5 ms fixed (fitted: current rule = 21.6/s live) */
            double fps = (1.0 - r.over / 100.0) * 1e6 / (T_FIELD_US + r.wait + 9500.0);
            printf("   limit %5.0f us: overrun %5.2f %%  armed %5.1f %%  mean arm at %5.0f us  mean wait for DMA %5.0f us  delivered %5.2f fields/s\n", lims[l], r.over, r.armed, r.armat, r.wait, fps); }
    }
    printf("%s\n", ok ? "PASS" : "FAIL"); return !ok;
}
