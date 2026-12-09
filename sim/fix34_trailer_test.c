/* fix34 trailer bit28/27 parser test: extract of m7_strip_trailer from s2_sdr_daemon_fix34.c. Build: gcc -Wall -o t fix34_trailer_test.c; ./t (expect dead=2 reused=2). Regenerate the extract if the daemon changes. */
typedef unsigned int u32; typedef unsigned long long u64; typedef unsigned char u8;
#define M7_TRAILER_MAGIC     0x4d374658u
static u32 g_m7_failtest,g_m7_mode_used,g_m7_cd[64],g_m7_cu[64],g_m7_n; static const char*g_m7_bad_why;
static u32 g_ovl, g_ov_hint_n, g_ov_armed_n, g_ov_over_n, g_ov_drop;
#define CS_DG_MAGIC  0x53434744u   /* 'DGCS': try3 diag block (16 LE words) sent before the 16-B trailer by the cs hook */
#define CS_DG_BYTES  64u
static u32 g_dg_w[16], g_dg_n, g_dg_path[4], g_dg_first_n, g_dg_first_bad;   /* try3: last diag block, blocks seen, per-path counts, first windows after arm, first windows that were not OK */
static u32 g_cs_dead_n, g_cs_reused_n;   /* fix34: trailer bit28 = ring dead, bit27 = ring reused (cs hook only; other hooks never set them). Counts only, nothing is dropped */
#define CS_TR_DEAD   0x10000000u   /* trailer mode bit28: cs ring follower saw the ring stop */
#define CS_TR_REUSED 0x08000000u   /* trailer mode bit27: cs reused the armed ring (no re-arm this window) */
#define OV_TR_ARMED  0x20000000u   /* trailer mode bit29: next field was armed during this demod */
#define OV_TR_OVERRUN 0x40000000u  /* trailer mode bit30: overrun, this window's samples may be torn */
static int m7_strip_trailer(u32 status, u32 *len, const u8 *payload)
{
    (void)status;   /* 12-08 fix: NOT an error code - it is the capture status word (ring write pointer | wrap bit0, e.g.
                     * 0x731d....), exactly as in a cmd-16 reply, which fix26 never checks; refusing status != 0 refused every reply */
    if (*len < 32u || !payload) { g_m7_bad_why = "short"; return -1; }
    const u8 *t = payload + *len - 16u; u32 w[4];
    for (int i = 0; i < 4; i++) w[i] = (u32)t[4*i] | (u32)t[4*i+1] << 8 | (u32)t[4*i+2] << 16 | (u32)t[4*i+3] << 24;
    if (w[0] != M7_TRAILER_MAGIC) { g_m7_bad_why = "magic"; return -1; }
    if (g_m7_failtest == 1) { g_m7_failtest = 0; g_m7_bad_why = "failtest"; return -1; }   /* forced refusal of a GOOD reply */
    if (g_ovl) {   /* fix33: only with set-overlap 1; the fa/settlegap hooks never set bit29/30 */
        if (w[1] & OV_TR_ARMED) g_ov_armed_n++;
        if (w[1] & OV_TR_OVERRUN) { g_ov_over_n++; g_ov_drop = 1; *len -= 16u; return 1; }   /* drop this window; NOT a cmd-18 failure (see s2_recv) */
    }
    if (w[1] & CS_TR_DEAD) g_cs_dead_n++;   /* fix34 */
    if (w[1] & CS_TR_REUSED) g_cs_reused_n++;
    g_m7_mode_used = w[1]; g_m7_cd[g_m7_n & 63u] = w[2]; g_m7_cu[g_m7_n & 63u] = w[3]; g_m7_n++;
    *len -= 16u;
    if (*len >= 16u + CS_DG_BYTES) {   /* try3: strip the cs diag block when present (its magic sits right before the trailer) */
        const u8 *g = payload + *len - CS_DG_BYTES; u32 gw[16];
        for (int i = 0; i < 16; i++) gw[i] = (u32)g[4*i] | (u32)g[4*i+1] << 8 | (u32)g[4*i+2] << 16 | (u32)g[4*i+3] << 24;
        if (gw[0] == CS_DG_MAGIC) {
            for (int i = 0; i < 16; i++) g_dg_w[i] = gw[i];
            g_dg_n++; if ((gw[1] & 0xffu) < 4u) g_dg_path[gw[1] & 0xffu]++;
            if ((gw[1] >> 8) & 1u) { g_dg_first_n++; if ((gw[1] >> 24) != 0u) g_dg_first_bad++; }   /* bit8 = first window after arm; rc byte 0 = OK */
            *len -= CS_DG_BYTES;
        }
    }
    return 0;
}
#include <stdio.h>
int main(){u8 b[32]={0};u32 l=32;u32 m=M7_TRAILER_MAGIC;
 u32 modes[3]={0x10000000u,0x08000000u,0x18000000u};
 for(int k=0;k<3;k++){u8 t[16];u32 w[4]={m,modes[k],0,0};for(int i=0;i<16;i++)t[i]=(w[i/4]>>(8*(i%4)))&255;for(int i=0;i<16;i++)b[16+i]=t[i];l=32;m7_strip_trailer(0,&l,b);}
 printf("dead=%u reused=%u (expect 2 2)\n",g_cs_dead_n,g_cs_reused_n);
 int fail=!(g_cs_dead_n==2&&g_cs_reused_n==2);
 /* try3: reply = info(16) + data(8) + diag(64) + trailer(16); len must shrink to 24 and the diag words must be parsed; a reply without a diag block must stay untouched */
 {u8 r[16+8+64+16]={0};u32 dg[16]={CS_DG_MAGIC,3u|(1u<<8)|(1u<<16)|(3u<<24),111u,222u,333u,444u,0x203u,7u,9u,5u|(2u<<16),1000u,0u,100u,12388u,100u,1u};
  u32 tw[4]={M7_TRAILER_MAGIC,0x10000000u,0,0};
  for(int i=0;i<64;i++)r[24+i]=(dg[i/4]>>(8*(i%4)))&255;
  for(int i=0;i<16;i++)r[88+i]=(tw[i/4]>>(8*(i%4)))&255;
  u32 L=sizeof r; int rc=m7_strip_trailer(0,&L,r);
  printf("diag: rc=%d len=%u (expect 0 24) n=%u path3/2/1=%u/%u/%u first=%u/%u w[7]=%u w[8]=%u w[12..13]=%u,%u\n",rc,L,g_dg_n,g_dg_path[3],g_dg_path[2],g_dg_path[1],g_dg_first_n,g_dg_first_bad,g_dg_w[7],g_dg_w[8],g_dg_w[12],g_dg_w[13]);
  fail|=!(rc==0&&L==24&&g_dg_n==1&&g_dg_path[3]==1&&g_dg_first_n==1&&g_dg_first_bad==1&&g_dg_w[7]==7&&g_dg_w[8]==9&&g_dg_w[13]==12388u);
  u8 r2[16+8+64+16]={0}; /* no diag block: same length buffer, zero bytes where the diag would be */
  for(int i=0;i<16;i++)r2[88+i]=(tw[i/4]>>(8*(i%4)))&255;
  L=sizeof r2; rc=m7_strip_trailer(0,&L,r2);
  printf("nodiag: rc=%d len=%u (expect 0 88) n=%u (expect 1)\n",rc,L,g_dg_n); fail|=!(rc==0&&L==88&&g_dg_n==1);}
 printf(fail?"FAIL\n":"PASS\n"); return fail;}
