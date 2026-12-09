/* hosttest.c - fmd_run vs fmd_run_fast (modes 1,2; host gather = plain C of the LDM runs, SAME splitting code)
 * on real captures (int16 [I0,Q0,I1,Q1] pairs, 8 B each). Build:
 *   gcc -O2 -DFMD_HOST_GATHER -I. hosttest.c -o hosttest ; run: ./hosttest file.bin ...
 * Adapted from sim/onradio_hosttest.c (file layout / slot handling). Exit 1 on any mismatch. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "s2_fm_disc_fast2.h"

static unsigned long g_cases, g_samples, g_bad;

/* one command-like pass: segments A and B (as run_fm_demod_cmd), chunked, output into out */
static uint32_t run_cmd(int mode, const uint32_t *ring, uint32_t np, uint32_t sk, uint32_t wrap,
                        uint32_t slot, int32_t di, int32_t dq, uint32_t chunk, int8_t *out,
                        int32_t *fpi, int32_t *fpq)
{
    uint32_t a_start, a_cnt, b_start = sk, b_cnt = 0, o = 0;
    if (wrap > 0 && wrap < np) { a_start = wrap > sk ? wrap : sk; a_cnt = np - a_start; b_cnt = wrap > sk ? wrap - sk : 0; }
    else { a_start = sk; a_cnt = np - sk; }
    uint32_t ss[2] = { a_start, b_start }, sc[2] = { a_cnt, b_cnt };
    for (int sg = 0; sg < 2; sg++) {
        int32_t pi = 0, pq = 0; int hp = 0;
        for (uint32_t done = 0; done < sc[sg]; ) {
            uint32_t n = sc[sg] - done; if (n > chunk) n = chunk;
            uint32_t st = (ss[sg] + done) % np;
            if (mode == 0) fmd_run(ring, np, st, n, slot, di, dq, &pi, &pq, &hp, out + o);
            else if (mode == 3) fmd_run_fast2(ring, np, st, n, slot, di, dq, &pi, &pq, &hp, out + o, 2u); else fmd_run_fast(ring, np, st, n, slot, di, dq, &pi, &pq, &hp, out + o, (uint32_t)mode);
            o += n; done += n;
        }
        *fpi = pi; *fpq = pq;
    }
    return o;
}


/* random/edge test of the 4-way atan against fmd_atan2_q6: log-uniform magnitudes, all sign/octant combos */
static unsigned long atan_test(unsigned long n)
{
    uint64_t z = 88172645463325252ull; unsigned long bad = 0;
    for (unsigned long k = 0; k < n; k += 4) {
        int32_t y[4], x[4];
        for (int i = 0; i < 4; i++) {
            z ^= z << 13; z ^= z >> 7; z ^= z << 17;
            int by = (int)(z & 31), bx = (int)((z >> 5) & 31), md = (int)((z >> 10) & 7);
            int32_t my = (int32_t)((z >> 16) & ((1u << by) - 1u)) , mx = (int32_t)((z >> 36) & ((1u << bx) - 1u));
            if (md == 0) { mx = my + (int32_t)((z >> 56) & 3) - 1; if (mx < 0) mx = 0; }   /* near 45 deg */
            if (md == 1) { my = (int32_t)((z >> 56) & 3); }                                  /* tiny y */
            if (md == 2) { mx = (int32_t)((z >> 56) & 3); }                                  /* tiny x */
            y[i] = (z & (1ull << 60)) ? -my : my; x[i] = (z & (1ull << 61)) ? -mx : mx;
            if (y[i] >= (1 << 30)) y[i] = (1 << 30) - 1;
            if (x[i] >= (1 << 30)) x[i] = (1 << 30) - 1;
        }
        uint32_t v = fmd2_atan4(y, x);
        for (int i = 0; i < 4; i++) if ((int8_t)(v >> (8 * i)) != (int8_t)fmd_atan2_q6(y[i], x[i])) { if (++bad < 5) fprintf(stderr, "ATAN MISMATCH y=%d x=%d\n", y[i], x[i]); }
    }
    return bad;
}
int main(int argc, char **argv)
{
    { unsigned long n = 400000000ul; unsigned long b = atan_test(n); printf("atan4 random cases=%lu mismatches=%lu\n", n, b); g_bad += b; }
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); if (!f) { perror(argv[a]); return 1; }
        fseek(f, 0, SEEK_END); long nb = ftell(f); fseek(f, 0, SEEK_SET);
        uint32_t *ring = malloc(nb + 64); if (fread(ring, 1, nb, f) != (size_t)nb) return 1; fclose(f);
        uint32_t np0 = nb / 8; if (np0 < 64) continue;
        for (uint32_t slot = 0; slot < 2; slot++) {
            int64_t si = 0, sq = 0; for (uint32_t k = 0; k < np0; k += 7) { si += (int16_t)(ring[2*k+slot] & 0xffff); sq += (int16_t)(ring[2*k+slot] >> 16); }
            int32_t di = (int32_t)(si / (int64_t)((np0 + 6) / 7)), dq = (int32_t)(sq / (int64_t)((np0 + 6) / 7));
            uint32_t nps[4] = { np0, np0 - 1, np0 - 3, np0 - 5 };   /* ring length: odd lengths -> wrap lands at odd positions */
            uint32_t sks[4] = { 0, 1, 3, np0 / 3 };
            uint32_t wraps[7] = { 0, 1, 4, 5, 1001, np0 / 2 + 3, np0 - 6 };
            uint32_t chunks[2] = { 32752, 1237 };                   /* 1237: chunk edges at odd, non multiple-of-4 positions */
            for (int ni = 0; ni < 4; ni++) for (int si_ = 0; si_ < 4; si_++) for (int wi = 0; wi < 7; wi++) for (int ci = 0; ci < 2; ci++) {
                uint32_t np = nps[ni], sk = sks[si_], wrap = wraps[wi];
                if (sk >= np || wrap >= np) continue;
                int8_t *ref = malloc(np + 8), *got = malloc(np + 8);
                int32_t rpi, rpq;
                uint32_t nr = run_cmd(0, ring, np, sk, wrap, slot, di, dq, chunks[ci], ref, &rpi, &rpq);
                for (int mode = 3; mode <= 3; mode++) for (int off = 0; off < 2; off++) {  /* off=1: output not 4-byte aligned */
                    int8_t *g = malloc(np + 16); memset(g, 0x55, np + 16);
                    int32_t gpi, gpq;
                    uint32_t ng = run_cmd(mode, ring, np, sk, wrap, slot, di, dq, chunks[ci], g + off, &gpi, &gpq);
                    int bad = (ng != nr) || memcmp(ref, g + off, nr) || gpi != rpi || gpq != rpq;
                    g_cases++; g_samples += nr;
                    if (bad) { g_bad++; if (g_bad < 10) fprintf(stderr, "MISMATCH %s slot%u np%u sk%u wrap%u chunk%u mode%d off%d\n", argv[a], slot, np, sk, wrap, chunks[ci], mode, off); }
                    free(g);
                }
                (void)got; free(ref); free(got);
            }
        }
        free(ring);
    }
    printf("cases=%lu samples_compared=%lu mismatches=%lu -> %s\n", g_cases, g_samples, g_bad, g_bad ? "FAIL" : "BYTE-IDENTICAL");
    return g_bad != 0;
}
