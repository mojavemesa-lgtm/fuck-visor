/* hosttest.c (fix31) - host test of s2_pairfast.h (the SAME file the M7 runs; only the LDM gather is C here,
 * -DFMD_HOST_GATHER). Compares the fast pair reader against the slow reference byte for byte:
 *   T1 pf_fmd_run == pp_fmd_run  (real captures, stride 1/2, slot 0/1, read_mode 0-3, start/count/wrap sweep,
 *      chunked continuation like the hook, dst misalignment 0-3)
 *   T2 pf_decide == pp_decide    (real captures, masks 0x03/0x0c/0x04, pick 0-2, read_mode 0-3, wrap segments)
 *   T3 synthetic hold/no-hold rings incl. odd and tiny ring sizes (edges of the group rule)
 *   T4 request counts per hook window (LDR vs LDM8) -> cycles with the probe costs of notes/m7-speed-1208.md
 * Captures: ./ac/N.3.bin / N.c.bin (int16 [I0,Q0,I1,Q1] per pair, 15360 pairs).
 * build+run: sim/fix31_hosttest.sh (also builds the daemon test).
 * -DPF_ARM: the qemu Cortex-M7 harness (sim/hook_m7pick2/qemu/run.sh): real LDM asm (no FMD_HOST_GATHER),
 *   files via semihosting, first PF_ARM files pairs N.3/N.c only (qemu is slow). SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#ifndef PF_ARM
#include <dirent.h>
#endif
static unsigned long long g_ldr, g_ldm8, g_ldm4, g_slow;
#define FMD_CNT_LDR()   (g_ldr++)
#define FMD_CNT_LDM(n)  ((n) == 8 ? g_ldm8++ : g_ldm4++)
#define PF_COUNT_SLOW(n) (g_slow += (n))
#include "s2_pairfast.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 10) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

/* run both readers over [start, count) in chunks of `chunk`, dst offset `off`; return 1 if equal */
static int cmp_run(const uint32_t *ring, uint32_t np, uint32_t start, uint32_t count, uint32_t stride,
                   uint32_t slot, uint32_t mode, uint32_t chunk, uint32_t off, int32_t dci, int32_t dcq)
{
    int8_t *a = malloc(count + 8), *b = malloc(count + 8);
    int32_t pa = 0, qa = 0, pb = 0, qb = 0; int ha = 0, hb = 0;
    for (uint32_t done = 0; done < count;) {
        uint32_t n = count - done; if (n > chunk) n = chunk;
        uint32_t s = (start + done * stride) % np;
        pp_fmd_run(ring, np, s, n, stride, slot, dci, dcq, &pa, &qa, &ha, a + done);
        /* off shifts the destination like the hook's 16-B info prefix / unaligned chunks */
        int8_t *tmp = malloc(n + 8);
        pf_fmd_run(ring, np, s, n, stride, slot, dci, dcq, &pb, &qb, &hb, tmp + off, mode);
        memcpy(b + done, tmp + off, n); free(tmp);
        done += n;
    }
    int eq = memcmp(a, b, count) == 0 && pa == pb && qa == qb && ha == hb;
    free(a); free(b);
    return eq;
}

static void t1_ring(const uint32_t *ring, uint32_t np, const char *name, unsigned long *nrun)
{
    for (uint32_t stride = 1; stride <= 2; stride++)
        for (uint32_t slot = 0; slot < 2; slot++)
            for (uint32_t mode = 0; mode < 4; mode++)
                for (int t = 0; t < 24; t++) {
                    uint32_t start = (t < 8) ? (uint32_t)t : (t < 12 ? np - 1 - (uint32_t)(t - 8) * 3 : rnd() % np);
                    uint32_t maxc = np / stride; uint32_t count = (t % 3 == 0) ? maxc : 1 + rnd() % maxc;
                    uint32_t chunk = (t & 1) ? count : 1 + rnd() % 5000;
                    uint32_t off = (uint32_t)t & 3u;
                    int32_t dci = (int32_t)(rnd() % 64) - 32, dcq = (int32_t)(rnd() % 64) - 32;
                    (*nrun)++;
                    CHECK(cmp_run(ring, np, start, count, stride, slot, mode, chunk, off, dci, dcq),
                          "T1 %s stride %u slot %u mode %u start %u count %u chunk %u off %u", name, stride, slot, mode, start, count, chunk, off);
                }
}

static void t2_ring(const uint32_t *ring, uint32_t np, const char *name, unsigned long *nrun)
{
    static const uint32_t masks[3] = { 0x03, 0x0c, 0x04 };
    int32_t dc[4]; uint32_t rms[2]; uint64_t le[4];
    pp_measure(ring, np, dc, rms, le);
    int8_t *ta = aligned_alloc(32, PP_PRE_N + 64), *tb = aligned_alloc(32, PP_PRE_N + 64);
    for (int m = 0; m < 3; m++)
        for (uint32_t pick = 0; pick < 3; pick++)
            for (uint32_t rm = 0; rm < 4; rm++)
                for (int w = 0; w < 3; w++) {
                    uint32_t a_start = 0, a_cnt = np, b_start = 0, b_cnt = 0;
                    if (w == 1) { uint32_t wr = np / 3; a_start = wr; a_cnt = np - wr; b_cnt = wr; }       /* wrapped ring */
                    if (w == 2) { uint32_t wr = np - 777; a_start = wr; a_cnt = np - wr; b_cnt = wr; } /* B longer */
                    struct pp_pick ra, rb;
                    memset(&ra, 0x55, sizeof ra); memset(&rb, 0xaa, sizeof rb);
                    pp_decide(ring, np, a_start, a_cnt, b_start, b_cnt, pick, masks[m], rms, le, dc, ta, &ra);
                    pf_decide(ring, np, a_start, a_cnt, b_start, b_cnt, pick, masks[m], rms, le, dc, tb + (rm & 1), &rb, rm);
                    (*nrun)++;
                    CHECK(memcmp(&ra, &rb, sizeof ra) == 0, "T2 %s mask %02x pick %u rm %u w %d: slot %u/%u clk %u,%u/%u,%u",
                          name, masks[m], pick, rm, w, ra.slot, rb.slot, ra.clk[0], ra.clk[1], rb.clk[0], rb.clk[1]);
                }
    free(ta); free(tb);
}

/* ring of np pairs; hold = each word repeated over 2 pairs (0x03 layout) */
static uint32_t *synth(uint32_t np, int hold)
{
    uint32_t *r = malloc(np * 8u);
    double ph = 0;
    for (uint32_t k = 0; k < np; k++) {
        uint32_t kk = hold ? (k & ~1u) : k;
        if (!hold || (k & 1u) == 0u) ph += 0.3 + 0.2 * __builtin_sin(kk * 0.001) + ((rnd() % 100) == 0 ? 2.5 : 0.0);
        int16_t i0 = (int16_t)(800 * __builtin_cos(ph)), q0 = (int16_t)(800 * __builtin_sin(ph));
        int16_t i1 = (int16_t)(300 * __builtin_cos(-ph * 1.3)), q1 = (int16_t)(rnd() % 7);
        r[2 * k] = (uint16_t)i0 | ((uint32_t)(uint16_t)q0 << 16);
        r[2 * k + 1] = (uint16_t)i1 | ((uint32_t)(uint16_t)q1 << 16);
    }
    return r;
}

static int load(const char *path, uint32_t **ring, uint32_t *np)
{
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    *ring = aligned_alloc(32, (size_t)((sz + 31) & ~31L)); *np = (uint32_t)(sz / 8);
    size_t got = fread(*ring, 1, (size_t)sz, f); fclose(f);
    return got == (size_t)sz && *np > 0;
}

/* T4: request counts of one hook window = demod of the picked slot over the whole window + pre-check both slots */
static void t4_counts(uint32_t np, int hold, const char *label)
{
    uint32_t *r = synth(np, hold), stride = hold ? 2u : 1u, n = np / stride;
    int8_t *d = aligned_alloc(32, n + 64);
    for (uint32_t mode = 0; mode <= 2; mode += 2) {
        g_ldr = g_ldm8 = g_ldm4 = g_slow = 0;
        int32_t pi = 0, pq = 0; int hp = 0;
        pf_fmd_run(r, np, 0, n, stride, 0, 0, 0, &pi, &pq, &hp, d + 16, mode);
        unsigned long long ldr = g_ldr + g_slow, l8 = g_ldm8;
        double cyc = ldr * 50.1 + l8 * 76.0;
        printf("T4 %s mode %u: %u samples, %llu LDR + %llu LDM8 requests = %.2fM read cycles (%.1f cyc/sample)\n",
               label, mode, n, ldr, l8, cyc / 1e6, cyc / n);
    }
    free(r); free(d);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "./ac";
    unsigned long n1 = 0, n2 = 0, n3 = 0; int files = 0;
#ifdef PF_ARM
    for (int fi = 0; fi < 2 * PF_ARM; fi++) {
        char nmb[32], path[512];
        snprintf(nmb, sizeof nmb, "%d.%c.bin", fi / 2, (fi & 1) ? 'c' : '3');
        snprintf(path, sizeof path, "%s/%s", dir, nmb);
        const char *dname = nmb;
#else
    DIR *dd = opendir(dir);
    CHECK(dd != NULL, "cannot open %s", dir);
    struct dirent *de;
    while (dd && (de = readdir(dd))) {
        size_t L = strlen(de->d_name);
        if (L < 5 || strcmp(de->d_name + L - 4, ".bin")) continue;
        char path[512]; snprintf(path, sizeof path, "%s/%s", dir, de->d_name);
        const char *dname = de->d_name;
#endif
        uint32_t *ring, np;
        if (!load(path, &ring, &np)) { CHECK(0, "cannot read %s", path); continue; }
        t1_ring(ring, np, dname, &n1);
        t2_ring(ring, np, dname, &n2);
        files++; free(ring);
    }
#ifdef PF_ARM
    CHECK(files == 2 * PF_ARM, "only %d capture files", files);
#else
    if (dd) closedir(dd);
    CHECK(files >= 80, "only %d capture files", files);
#endif
    printf("T1 pf_fmd_run == pp_fmd_run on %d captures: %lu runs\n", files, n1);
    printf("T2 pf_decide == pp_decide on %d captures: %lu decisions\n", files, n2);
    static const uint32_t sizes[] = { 3, 7, 8, 9, 15, 16, 17, 31, 33, 64, 257, 1024, 1031, 4100, 15360, 15361 };
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
        for (int hold = 0; hold < 2; hold++) {
            uint32_t *r = synth(sizes[i], hold); char nm[32]; snprintf(nm, sizeof nm, "synth%u%s", sizes[i], hold ? "h" : "");
            t1_ring(r, sizes[i], nm, &n3);
            if (sizes[i] >= 1024) t2_ring(r, sizes[i], nm, &n3);
            free(r);
        }
    printf("T3 synthetic rings (sizes 3..15361, hold/no-hold): %lu checks\n", n3);
    t4_counts(245760u, 0, "0x0c-like stride 1 (245760 pairs)");
    t4_counts(245760u, 1, "0x03-like stride 2 (245760 pairs)");
    printf("RESULT: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
