/* cs_asm_qemu.c - runs the REAL Thumb-2 asm of s2_cs_demod.h (even + odd lane) on a Cortex-M7 under qemu (mps2-an500, semihosting)
 * and compares every output byte with a C model of the same maths (SMUSDX/SMUAD/sdiv as in cs_lut_hosttest.c pa_out). PASS = all equal, |q|<=127.
 * Build/run: see cs_asm_qemu.sh. Cycle counts are NOT measured here (qemu does not model M7 timing). */
#include <stdint.h>
#include "s2_cs_demod.h"
static void sh(uint32_t op, const void *arg) { register uint32_t r0 __asm__("r0") = op; register const void *r1 __asm__("r1") = arg; __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory"); }
static void puts0(const char *s) { sh(4u, s); }
static void putn(const char *tag, uint32_t v) { char b[48]; int n = 0; while (*tag) b[n++] = *tag++; char t[11]; int m = 0; if (!v) t[m++] = '0'; while (v) { t[m++] = '0' + v % 10; v /= 10; } while (m) b[n++] = t[--m]; b[n++] = '\n'; b[n] = 0; puts0(b); }
#define SMUSDX(a,b) ((int32_t)(int16_t)(a) * (int32_t)(int16_t)((b) >> 16) - (int32_t)(int16_t)((a) >> 16) * (int32_t)(int16_t)(b))
#define SMUAD(a,b)  ((int32_t)(int16_t)(a) * (int32_t)(int16_t)(b) + (int32_t)(int16_t)((a) >> 16) * (int32_t)(int16_t)((b) >> 16))
static int8_t pa_out(uint32_t a, uint32_t b, uint32_t c, uint32_t sh_)
{
    int32_t cc = SMUSDX(a, b) + SMUSDX(b, c);
    int32_t d = SMUAD(a, b) + SMUAD(b, c); if (d < 0) d = 0;
    uint32_t ac = (uint32_t)(cc < 0 ? -cc : cc) + (uint32_t)d;
    int32_t den = (int32_t)(ac >> sh_) + 1;
    int32_t num = (cc >> sh_) * 127;
    return (int8_t)(num / den);
}
static uint32_t g_src[8 * 256], g_st[2];
static int8_t g_dst[2 * 256], g_ref[2 * 256];
static uint32_t rng = 12345u;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }
int main(void)
{
    uint32_t bad = 0, maxq = 0, tests = 0;
    for (uint32_t lane = 0; lane < 2u; lane++) {
        for (uint32_t t = 0; t < 40u; t++) {
            uint32_t amp = 1u << (4u + t % 11u);                 /* 16 .. 16384 */
            for (uint32_t i = 0; i < 8u * 256u; i++) {
                uint32_t w = (uint32_t)(int16_t)((int32_t)(rnd() % (2u * amp)) - (int32_t)amp) | ((uint32_t)(uint16_t)((int32_t)(rnd() % (2u * amp)) - (int32_t)amp) << 16);
                g_src[i] = w;                                     /* random I/Q = worst case phase steps in both lanes */
            }
            uint32_t prev = g_src[lane];
            uint32_t sh_ = fms_pa_shift(fms_energy(g_src, 256u, lane));
            g_st[0] = prev; g_st[1] = sh_;
            if (lane) fms_block_pa_odd(g_src, 256u, g_dst, g_st); else fms_block_pa(g_src, 256u, g_dst, g_st);
            for (uint32_t k = 0; k < 256u; k++) {
                const uint32_t *s = g_src + 8u * k + lane;
                g_ref[2u*k]     = pa_out(prev, s[0], s[2], sh_);
                g_ref[2u*k + 1] = pa_out(s[2], s[4], s[6], sh_);
                prev = s[6];
            }
            for (uint32_t k = 0; k < 512u; k++) { tests++; if (g_dst[k] != g_ref[k]) bad++; uint32_t a = g_dst[k] < 0 ? (uint32_t)-g_dst[k] : (uint32_t)g_dst[k]; if (a > maxq) maxq = a; }
            if (g_st[0] != prev) bad++;                           /* new prev word = last lane word of the block */
        }
    }
    putn("outputs compared: ", tests); putn("mismatches: ", bad); putn("max |q|: ", maxq);
    puts0(bad == 0 && maxq <= 127u ? "PASS\n" : "FAIL\n");
    uint32_t ex[2] = { 0x20026u, 0u }; sh(0x20u, ex);             /* SYS_EXIT_EXTENDED stub: ADP_Stopped_ApplicationExit */
    for (;;) {}
}
extern uint32_t _estack;
void Reset_Handler(void) { main(); }
__attribute__((section(".vectors"), used)) static const void *vt[] = { &_estack, Reset_Handler };
