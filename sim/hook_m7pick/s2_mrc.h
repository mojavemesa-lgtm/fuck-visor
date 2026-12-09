/* SPDX-License-Identifier: GPL-3.0-only */
/* Derived from Twotoz/triversity (https://github.com/Twotoz/triversity, fpga/model/mrc_model.py), GPL-3.0-only: MRC envelope-moment weights and leaky phase tracker. This file is therefore GPL-3.0-only. Parked experiment (too slow on the radio-side processor); see notes/combine-1208.md. */
/* s2_mrc.h - fixed MRC of two receive chains (slot 0 + slot 1 of the capture ring) with a 7-tap LS equaliser.
 * Written 2026-12-09 for the m7pick-settlegap-mrc variant. Host-tested against sim/combine/cmb.py (mrc(a, b, eq=3)),
 * see sim/combine/mrc_hosttest.{c,py} and research/combine/m7-mrc-build-1209.md.
 *
 * Method (same as cmb.mrc, Twotoz-style envelope moments, GPL-3 idea; code here is our own integer/soft-double port):
 *   1. 7-tap complex LS FIR h that maps chain B onto chain A (trained on the first ntrain pairs), b' = h * b.
 *   2. per 128-pair block, leaky (2^-6) moments of |z|^2 and |z|^4 of A and b': r = m4/m2^2 in [1,2],
 *      a = min(sqrt(2-r), 31/32), S = a*m2, N = (1-a)*m2, w = sqrt(S)/N; the block uses the weights of the PREVIOUS block
 *      (block 0 its own), applied "one block late" like the RTL.
 *   3. phase tracker x = leaky(2^-7)(A * conj(b')), u = x/|x|; out = (wa*A + wb*b'*u) / (wa+wb)  (weights normalised, so the
 *      output keeps the input scale; FM demod is scale-invariant).
 * Output is written IN PLACE into slot 0 of the ring (the demod then runs on slot 0 as it does today), DC removed already.
 * Per-sample work is integer only (no FPU on this M7 build); per-block / per-window maths uses soft double (libgcc).
 * Memory reads of the ring are one pass per chain through small local buffers (ring RAM is slow to read). */
#ifndef S2_MRC_H
#define S2_MRC_H
#include <stdint.h>

#ifndef MRC_TRAIN_MAX
#define MRC_TRAIN_MAX 4096u        /* size of the static training buffers (pairs); host test builds with 32768 = whole window */
#endif
#ifndef MRC_BSS
#define MRC_BSS   /* hook: section attribute that puts the work arrays after all older .bss */
#endif
#ifndef MRC_CYC
#define MRC_CYC() 0u
#endif
#define MRC_K     3
#define MRC_NTAP  7
#define MRC_BLK   128u
#define MRC_QH    12               /* tap fixed point */

static inline double mrc_dsqrt(double x)
{
    if (!(x > 0.0)) return 0.0;
    union { double d; uint64_t u; } c; c.d = x;
    c.u = (c.u >> 1) + (1023ULL << 51);
    double g = c.d;
    for (int i = 0; i < 5; i++) g = 0.5 * (g + x / g);
    return g;
}

static inline uint32_t mrc_idx(uint32_t start, uint32_t i, uint32_t ring)
{
    uint32_t k = start + i;
    return k >= ring ? k - ring : k;
}
static inline int32_t mrc_lo(uint32_t w, int32_t dc) { return (int32_t)(int16_t)(w & 0xffffu) - dc; }
static inline int32_t mrc_hi(uint32_t w, int32_t dc) { return (int32_t)(int16_t)(w >> 16) - dc; }
static inline int32_t mrc_sat16(int64_t v) { return v > 32767 ? 32767 : (v < -32768 ? -32768 : (int32_t)v); }

/* complex sums of conj(b[u]) * b[u+d], u in [lo,hi) */
static inline void mrc_gsum(const int32_t *bi, const int32_t *bq, uint32_t lo, uint32_t hi, uint32_t d,
                            int64_t *sr, int64_t *si)
{
    int64_t r = 0, im = 0;
    for (uint32_t u = lo; u < hi; u++) {
        int32_t xr = bi[u], xi = bq[u], yr = bi[u + d], yi = bq[u + d];
        r  += (int64_t)xr * yr + (int64_t)xi * yi;      /* Re(conj(x) y) */
        im += (int64_t)xr * yi - (int64_t)xi * yr;      /* Im(conj(x) y) */
    }
    *sr += r; *si += im;
}

/* Train h (7 complex taps, Q12 in hr/hi) so that sum_k h[k] b[n-K+k] ~ a[n]. Returns 0 ok, 1 = fallback (identity). */
static int mrc_train(const volatile uint32_t *p, uint32_t ring, uint32_t start, uint32_t n,
                     int32_t dai, int32_t daq, int32_t dbi, int32_t dbq, uint32_t ntrain,
                     int32_t *hr, int32_t *hi)
{
    for (int k = 0; k < MRC_NTAP; k++) { hr[k] = 0; hi[k] = 0; }
    hr[MRC_K] = 1 << MRC_QH;
    uint32_t nt = ntrain < n ? ntrain : n;
    if (nt > MRC_TRAIN_MAX) nt = MRC_TRAIN_MAX;
    if (nt < 64u) return 1;       /* GUARD: too few pairs to solve, identity equaliser, reported via the fallback counter, 2026-12-09 */
    static MRC_BSS int32_t bi[MRC_TRAIN_MAX], bq[MRC_TRAIN_MAX], ai[MRC_TRAIN_MAX], aq[MRC_TRAIN_MAX];
    for (uint32_t i = 0; i < nt; i++) {
        uint32_t k = mrc_idx(start, i, ring);
        uint32_t wa = p[2u * k], wb = p[2u * k + 1u];
        ai[i] = mrc_lo(wa, dai); aq[i] = mrc_hi(wa, daq);
        bi[i] = mrc_lo(wb, dbi); bq[i] = mrc_hi(wb, dbq);
    }
    uint32_t M = nt - 2u * MRC_K;
    /* R[i][i+d] = P_d(M+i) - P_d(i), P_d(x) = sum_{u<x} conj(b[u]) b[u+d] */
    static MRC_BSS double Rr[MRC_NTAP][MRC_NTAP], Ri[MRC_NTAP][MRC_NTAP];   /* static: the hook task stack is only 4 KB */
    for (uint32_t d = 0; d < MRC_NTAP; d++) {
        int64_t Sr = 0, Si = 0;
        mrc_gsum(bi, bq, 0, M, d, &Sr, &Si);                 /* P_d(M) */
        for (uint32_t i = 0; i + d < MRC_NTAP; i++) {
            int64_t tr = Sr, ti = Si;
            int64_t hr_ = 0, hi_ = 0;
            mrc_gsum(bi, bq, M, M + i, d, &tr, &ti);          /* + sum_{u=M}^{M+i-1} */
            mrc_gsum(bi, bq, 0, i, d, &hr_, &hi_);            /* - P_d(i) */
            tr -= hr_; ti -= hi_;
            Rr[i][i + d] = (double)tr; Ri[i][i + d] = (double)ti;
            Rr[i + d][i] = (double)tr; Ri[i + d][i] = -(double)ti;   /* Hermitian */
        }
    }
    static MRC_BSS double Cr[MRC_NTAP], Ci[MRC_NTAP];
    for (int i = 0; i < MRC_NTAP; i++) {
        int64_t sr = 0, si = 0;
        for (uint32_t m = 0; m < M; m++) {                    /* conj(b[m+i]) * a[m+K] */
            int32_t xr = bi[m + i], xi = bq[m + i], yr = ai[m + MRC_K], yi = aq[m + MRC_K];
            sr += (int64_t)xr * yr + (int64_t)xi * yi;
            si += (int64_t)xr * yi - (int64_t)xi * yr;
        }
        Cr[i] = (double)sr; Ci[i] = (double)si;
    }
    /* complex Gauss-Jordan on [R | C], R is Hermitian positive definite (no pivoting) */
    for (int c = 0; c < MRC_NTAP; c++) {
        double pr = Rr[c][c], pi_ = Ri[c][c];
        double den = pr * pr + pi_ * pi_;
        if (!(den > 1e-6)) return 1;      /* GUARD: singular normal equations (all-zero chain), identity equaliser, counted, 2026-12-09 */
        double ir = pr / den, ii = -pi_ / den;
        for (int j = 0; j < MRC_NTAP; j++) {                  /* row c *= inv(pivot) */
            double xr = Rr[c][j], xi = Ri[c][j];
            Rr[c][j] = xr * ir - xi * ii; Ri[c][j] = xr * ii + xi * ir;
        }
        { double xr = Cr[c], xi = Ci[c]; Cr[c] = xr * ir - xi * ii; Ci[c] = xr * ii + xi * ir; }
        for (int r = 0; r < MRC_NTAP; r++) {
            if (r == c) continue;
            double fr = Rr[r][c], fi = Ri[r][c];
            for (int j = 0; j < MRC_NTAP; j++) {
                Rr[r][j] -= fr * Rr[c][j] - fi * Ri[c][j];
                Ri[r][j] -= fr * Ri[c][j] + fi * Rr[c][j];
            }
            Cr[r] -= fr * Cr[c] - fi * Ci[c];
            Ci[r] -= fr * Ci[c] + fi * Cr[c];
        }
    }
    for (int k = 0; k < MRC_NTAP; k++) {
        double xr = Cr[k] * (double)(1 << MRC_QH), xi = Ci[k] * (double)(1 << MRC_QH);
        /* GUARD: |tap| > 32 means a bad solve; keep identity and count it (taps are Q12 in int32), 2026-12-09 */
        if (xr > 131071.0 || xr < -131071.0 || xi > 131071.0 || xi < -131071.0) return 1;
        hr[k] = (int32_t)(xr + (xr >= 0 ? 0.5 : -0.5));
        hi[k] = (int32_t)(xi + (xi >= 0 ? 0.5 : -0.5));
    }
    return 0;
}

static inline uint32_t mrc_clz32(uint32_t x) { return x ? (uint32_t)__builtin_clz(x) : 32u; }

/* weight w = sqrt(S)/N from the leaky accumulators A2 = 64*mean(p), A4 = 64*mean(p^2) */
static inline double mrc_weight(int64_t A2, int64_t A4)
{
    if (A2 <= 0) return 0.0;
    double m2 = (double)A2 * (1.0 / 64.0), m4 = (double)A4 * (1.0 / 64.0);
    double r = m4 / (m2 * m2);
    if (r < 1.0) r = 1.0;
    if (r > 2.0) r = 2.0;
    double a = mrc_dsqrt(2.0 - r);
    if (a > 31.0 / 32.0) a = 31.0 / 32.0;
    double S = a * m2, N = (1.0 - a) * m2;
    return mrc_dsqrt(S) / N;
}

/* GUARD: saturate pa/pb so they cannot wrap uint32 (review F7), added 2026-12-09; never fires on real signals */
#define MRC_PMAX 0x10000000LL

/* Combine n pairs starting at ring index `start` (circular over `ring` pairs). Chain A = word 0, chain B = word 1 of each pair.
 * Output (DC removed, saturated int16 I | Q<<16) replaces word 0. Returns 0 ok, 1 = equaliser fell back to identity. */
static int mrc_run(volatile uint32_t *p, uint32_t ring, uint32_t start, uint32_t n,
                   int32_t dai, int32_t daq, int32_t dbi, int32_t dbq, uint32_t ntrain, uint32_t *cyc_train)
{
    int32_t hr[MRC_NTAP], hi[MRC_NTAP];
    uint32_t c0 = MRC_CYC();
    int fb_ = mrc_train(p, ring, start, n, dai, daq, dbi, dbq, ntrain, hr, hi);
    if (cyc_train) *cyc_train = MRC_CYC() - c0;

    static MRC_BSS int32_t bli[MRC_BLK + 2 * MRC_K], blq[MRC_BLK + 2 * MRC_K];   /* static: the hook task stack is only 4 KB */
    static MRC_BSS int32_t ai[MRC_BLK], aq[MRC_BLK], bpr[MRC_BLK], bpi[MRC_BLK];
    int64_t A2a = 0, A4a = 0, A2b = 0, A4b = 0;
    int64_t xr = 0, xi = 0;
    int32_t mg = 0; int sprev = 0;
    uint32_t fa = 32768u, fb = 0u;           /* weights of the chunk in use (Q15) */
    uint32_t pfa = 32768u, pfb = 0u;         /* weights computed at the end of the previous full block */

    for (uint32_t j = 0; j < MRC_BLK + 2u * MRC_K; j++) {       /* b[t0-3 .. t0+BLK+2], t0 = 0 */
        int32_t t = (int32_t)j - MRC_K;
        if (t < 0 || (uint32_t)t >= n) { bli[j] = 0; blq[j] = 0; continue; }
        uint32_t w = p[2u * mrc_idx(start, (uint32_t)t, ring) + 1u];
        bli[j] = mrc_lo(w, dbi); blq[j] = mrc_hi(w, dbq);
    }
    for (uint32_t t0 = 0; t0 < n; t0 += MRC_BLK) {
        uint32_t cnt = n - t0 < MRC_BLK ? n - t0 : MRC_BLK;
        for (uint32_t j = 0; j < cnt; j++) {
            uint32_t w = p[2u * mrc_idx(start, t0 + j, ring)];
            ai[j] = mrc_lo(w, dai); aq[j] = mrc_hi(w, daq);
        }
        /* equalised B and moments */
        for (uint32_t j = 0; j < cnt; j++) {
            int64_t sr = 0, si = 0;
            for (int k = 0; k < MRC_NTAP; k++) {
                sr += (int64_t)hr[k] * bli[j + k] - (int64_t)hi[k] * blq[j + k];
                si += (int64_t)hr[k] * blq[j + k] + (int64_t)hi[k] * bli[j + k];
            }
            bpr[j] = (int32_t)((sr + (1 << (MRC_QH - 1))) >> MRC_QH);
            bpi[j] = (int32_t)((si + (1 << (MRC_QH - 1))) >> MRC_QH);
            /* F6/F7: power sums in 64 bit, then saturated to MRC_PMAX (2^28; a full-scale A gives 2^27, so pa never clips) */
            int64_t paq = (int64_t)ai[j] * ai[j] + (int64_t)aq[j] * aq[j];
            int64_t pbq = (int64_t)bpr[j] * bpr[j] + (int64_t)bpi[j] * bpi[j];
            uint32_t pa = (uint32_t)((paq >> 4) > MRC_PMAX ? MRC_PMAX : (paq >> 4));
            uint32_t pb = (uint32_t)((pbq >> 4) > MRC_PMAX ? MRC_PMAX : (pbq >> 4));
            A2a += (int64_t)pa - (A2a >> 6); A4a += (int64_t)pa * pa - (A4a >> 6);
            A2b += (int64_t)pb - (A2b >> 6); A4b += (int64_t)pb * pb - (A4b >> 6);
        }
        if (cnt == MRC_BLK) {
            double wa = mrc_weight(A2a, A4a), wb = mrc_weight(A2b, A4b), ws = wa + wb;
            uint32_t nfa = 32768u, nfb = 0u;
            if (ws > 0.0) { nfa = (uint32_t)(wa / ws * 32768.0 + 0.5); nfb = 32768u - nfa; }
            if (t0 == 0) { pfa = nfa; pfb = nfb; }       /* block 0 uses its own weights, later blocks the previous one */
            fa = pfa; fb = pfb;
            pfa = nfa; pfb = nfb;
        }                                                /* partial tail block: keeps fa/fb of the last full block */
        /* phase tracker + weighted sum, written in place into word 0 */
        for (uint32_t j = 0; j < cnt; j++) {
            int64_t prr = (int64_t)ai[j] * bpr[j] + (int64_t)aq[j] * bpi[j];
            int64_t pri = (int64_t)aq[j] * bpr[j] - (int64_t)ai[j] * bpi[j];
            xr += prr - (xr >> 7); xi += pri - (xi >> 7);
            uint64_t ax = (uint64_t)(xr < 0 ? -xr : xr), ay = (uint64_t)(xi < 0 ? -xi : xi);
            uint64_t mx = ax > ay ? ax : ay;
            uint32_t hi32 = (uint32_t)(mx >> 32), lo32 = (uint32_t)mx;
            int bits = hi32 ? 64 - (int)mrc_clz32(hi32) : 32 - (int)mrc_clz32(lo32);
            int s = bits > 15 ? bits - 15 : 0;
            int32_t xr2 = (int32_t)(xr >> s), xi2 = (int32_t)(xi >> s);
            int32_t ur = 0, ui = 0;
            uint32_t n2 = (uint32_t)(xr2 * xr2) + (uint32_t)(xi2 * xi2);
            if (n2 != 0u) {
                int seeded = 0;
                if (mg <= 0) {
                    int32_t a1 = xr2 < 0 ? -xr2 : xr2, a2 = xi2 < 0 ? -xi2 : xi2;
                    mg = a1 > a2 ? a1 : a2; seeded = 1;
                } else if (s != sprev) {
                    mg = s > sprev ? mg >> (s - sprev) : mg << (sprev - s);
                    if (mg <= 0) mg = 1;
                    seeded = 1;
                }
                for (int it = seeded ? 3 : 1; it > 0; it--) mg = (int32_t)(((uint32_t)mg + n2 / (uint32_t)mg) >> 1);
                if (mg < 1) mg = 1;
                uint32_t inv = 0x40000000u / (uint32_t)mg;
                ur = (int32_t)(((int64_t)xr2 * (int64_t)inv) >> 15);
                ui = (int32_t)(((int64_t)xi2 * (int64_t)inv) >> 15);
            }
            sprev = s;
            int64_t br = ((int64_t)bpr[j] * ur - (int64_t)bpi[j] * ui) >> 15;
            int64_t bi_ = ((int64_t)bpr[j] * ui + (int64_t)bpi[j] * ur) >> 15;
            int64_t orr = ((int64_t)fa * ai[j] + (int64_t)fb * br + 16384) >> 15;
            int64_t oqq = ((int64_t)fa * aq[j] + (int64_t)fb * bi_ + 16384) >> 15;
            p[2u * mrc_idx(start, t0 + j, ring)] = ((uint32_t)mrc_sat16(orr) & 0xffffu) | ((uint32_t)mrc_sat16(oqq) << 16);
        }
        /* slide B window: keep last 2K, read the next BLK words (b[t0+BLK+3 ...]) */
        if (t0 + MRC_BLK < n) {
            for (int j = 0; j < 2 * MRC_K; j++) { bli[j] = bli[j + MRC_BLK]; blq[j] = blq[j + MRC_BLK]; }
            for (uint32_t j = 0; j < MRC_BLK; j++) {
                uint32_t t = t0 + MRC_BLK + MRC_K + j;
                if (t >= n) { bli[2 * MRC_K + j] = 0; blq[2 * MRC_K + j] = 0; continue; }
                uint32_t w = p[2u * mrc_idx(start, t, ring) + 1u];
                bli[2 * MRC_K + j] = mrc_lo(w, dbi); blq[2 * MRC_K + j] = mrc_hi(w, dbq);
            }
        }
    }
    return fb_;
}
#endif

