/* cs_expand_hosttest.c - try6 step 2: the SAME raw fms_block_pa block goes through (a) the old hook-side conversion (lut + duplicate loop, copied
 * verbatim from the old hook_m7pick_cs.c cs_block) and (b) the new daemon-side cs_expand_inplace; outputs must be byte-identical.
 * Also: all 255 q values, odd/short sizes. Build: gcc -O2 -Wall -Wextra -Ihook_m7pick_cs -o cs_expand_hosttest cs_expand_hosttest.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cs_expand.h"
static unsigned rs = 12345u;
static unsigned rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
int main(void)
{
    int bad = 0; unsigned long total = 0;
    for (int t = 0; t < 400; t++) {
        unsigned quads = (t == 0) ? 1u : (t == 1) ? 2048u : 1u + rnd() % 5000u, nq = quads * 2u;   /* 2 q per quad */
        int8_t *q = malloc(nq); unsigned char *old = malloc(nq * 2u), *nw = malloc(nq * 2u);
        for (unsigned k = 0; k < nq; k++) q[k] = (t == 2) ? (int8_t)((int)(k % 255u) - 127) : (int8_t)((int)(rnd() % 255u) - 127);   /* t=2: every q value */
        /* (a) old hook-side loop, verbatim */
        unsigned char *o = old;
        for (uint32_t k = 0; k < quads * 2u; k++) {
            uint8_t v = (uint8_t)cs_lut[q[k] + 127];
            o[2u * k] = v; o[2u * k + 1u] = v;
        }
        /* (b) new daemon side: raw bytes at the front of the buffer, expand in place */
        memcpy(nw, q, nq); cs_expand_inplace(nw, nq);
        if (memcmp(old, nw, nq * 2u)) { bad++; printf("MISMATCH t=%d quads=%u\n", t, quads); }
        total += nq * 2u; free(q); free(old); free(nw);
    }
    printf("cs_expand_hosttest: %lu output bytes compared, %d mismatching blocks: %s\n", total, bad, bad ? "FAIL" : "PASS");
    return bad != 0;
}
