/* cs_expand.h - daemon-side (A53) half of the cs discriminator, moved off the M7 in try6 step 2.
 * The M7 hook (hook_m7pick_cs) sends the RAW fms_block_pa output (int8 q, 2 per 32-B quad, trailer bit26 CS_TR_RAW). Here each q goes through
 * cs_lut (hook_m7pick_cs/cs_lut.h, made by gen_cs_lut.py) and is written twice (one q covers 2 input samples) = the old hook-side result, byte for byte.
 * Plain C, no libc; used by s2_sdr_daemon_fix35.c and by cs_expand_hosttest.c (same code in both). */
#ifndef CS_EXPAND_H
#define CS_EXPAND_H
#include "cs_lut.h"
#define CS_TR_RAW 0x04000000u   /* trailer mode bit26: payload after the 16-B info is raw q (half length) */
/* buf = [raw q bytes], n_raw of them; expands IN PLACE to 2*n_raw bytes (walks backwards so no raw byte is overwritten before it is read).
 * |q| <= 127 by construction (den > |num|): index q+127 is 0..254. Caller guarantees room for 2*n_raw bytes. */
static inline void cs_expand_inplace(unsigned char *buf, unsigned int n_raw)
{
    for (unsigned int k = n_raw; k-- > 0u; ) {
        unsigned char v = (unsigned char)cs_lut[(int)(signed char)buf[k] + 127];
        buf[2u * k] = v; buf[2u * k + 1u] = v;
    }
}
#endif
