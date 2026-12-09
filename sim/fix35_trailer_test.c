/* fix34 trailer bit28/27 parser test: m7_strip_trailer is the daemon's real code (fix35_trailer_test.sh cuts it out of s2_sdr_daemon_fix35.c). Run: sim/fix35_trailer_test.sh */
typedef unsigned int u32; typedef unsigned long long u64; typedef unsigned char u8;
#define M7_TRAILER_MAGIC     0x4d374658u
static u32 g_m7_failtest,g_m7_mode_used,g_m7_cd[64],g_m7_cu[64],g_m7_n; static const char*g_m7_bad_why;
static u32 g_ovl, g_ov_hint_n, g_ov_armed_n, g_ov_over_n, g_ov_drop;
#define CS_DG_MAGIC  0x53434744u   /* 'DGCS': try3 diag block (16 LE words) sent before the 16-B trailer by the cs hook */
#define CS_DG_BYTES  128u
static u32 g_dg_w[32], g_dg_n, g_dg_path[4], g_dg_first_n, g_dg_first_bad;   /* try3: last diag block, blocks seen, per-path counts, first windows after arm, first windows that were not OK */
static u32 g_cs_dead_n, g_cs_reused_n;   /* fix34: trailer bit28 = ring dead, bit27 = ring reused (cs hook only; other hooks never set them). Counts only, nothing is dropped */
#define CS_TR_DEAD   0x10000000u   /* trailer mode bit28: cs ring follower saw the ring stop */
#define CS_TR_REUSED 0x08000000u   /* trailer mode bit27: cs reused the armed ring (no re-arm this window) */
#define OV_TR_ARMED  0x20000000u   /* trailer mode bit29: next field was armed during this demod */
#define OV_TR_OVERRUN 0x40000000u  /* trailer mode bit30: overrun, this window's samples may be torn */
#include "cs_expand.h"   /* fix35 */
static u32 g_cs_raw_pending;
#include "strip_real.inc"   /* F6: the daemon's REAL m7_strip_trailer, cut out of s2_sdr_daemon_fix35.c by fix35_trailer_test.sh (no copy) */
#include <stdio.h>
#include <string.h>
static char *buf_u64(char *p, u64 v){char t[24];int i=0;if(v==0){*p++='0';*p=0;return p;}while(v){t[i++]=(char)('0'+(v%10u));v/=10u;}while(i--)*p++=t[i];*p=0;return p;}
static char *buf_x10(char *p, u64 v10) { p = buf_u64(p, v10 / 10u); *p++ = '.'; *p++ = (char)('0' + (v10 % 10u)); *p = 0; return p; }
static char *buf_x16(char *p, u32 v16) { return buf_x10(p, (u64)v16 * 10u / 16u); }
int main(){u8 b[32]={0};u32 l=32;u32 m=M7_TRAILER_MAGIC;
 u32 modes[3]={0x10000000u,0x08000000u,0x18000000u};
 for(int k=0;k<3;k++){u8 t[16];u32 w[4]={m,modes[k],0,0};for(int i=0;i<16;i++)t[i]=(w[i/4]>>(8*(i%4)))&255;for(int i=0;i<16;i++)b[16+i]=t[i];l=32;m7_strip_trailer(0,&l,b);}
 printf("dead=%u reused=%u (expect 2 2)\n",g_cs_dead_n,g_cs_reused_n);
 int fail=!(g_cs_dead_n==2&&g_cs_reused_n==2);
 /* try3: reply = info(16) + data(8) + diag(128) + trailer(16); len must shrink to 24 and the diag words must be parsed; a reply without a diag block must stay untouched */
 {u8 r[16+8+128+16]={0};u32 dg[32]={CS_DG_MAGIC,3u|(1u<<8)|(1u<<16)|(3u<<24),111u,222u,333u,444u,0x203u,7u,9u,5u|(2u<<16),1000u,0u,100u,12388u,100u,1u, 2480u,4000u,2900u,512u, 61440u,40960u,15000u,9u, 17u,3u,5u};   /* words 16..26: cpq min/max/avg x16 = 155.0/250.0/181.2, 512 blocks, writer 61440 quads, reader 40960, 15000 us, 9 windows, 17 laps, 3 giveups, 5 ok */
  u32 tw[4]={M7_TRAILER_MAGIC,0x10000000u,0,0};
  for(int i=0;i<128;i++)r[24+i]=(dg[i/4]>>(8*(i%4)))&255;
  for(int i=0;i<16;i++)r[152+i]=(tw[i/4]>>(8*(i%4)))&255;
  u32 L=sizeof r; int rc=m7_strip_trailer(0,&L,r);
  printf("diag: rc=%d len=%u (expect 0 24) n=%u path3/2/1=%u/%u/%u first=%u/%u w[7]=%u w[8]=%u w[12..13]=%u,%u\n",rc,L,g_dg_n,g_dg_path[3],g_dg_path[2],g_dg_path[1],g_dg_first_n,g_dg_first_bad,g_dg_w[7],g_dg_w[8],g_dg_w[12],g_dg_w[13]);
  fail|=!(rc==0&&L==24&&g_dg_n==1&&g_dg_path[3]==1&&g_dg_first_n==1&&g_dg_first_bad==1&&g_dg_w[7]==7&&g_dg_w[8]==9&&g_dg_w[13]==12388u);
  {   /* try6 step3: new diag words decoded and formatted like set-cs status (B/us x10 = quads*32*10/us; cpq = x16/16) */
    const u32 *d=g_dg_w; u64 wr10=(u64)d[20]*32u*10u/d[22], rd10=(u64)d[21]*32u*10u/d[22], blk10=(u64)32u*625u*16u*10u/d[18];
    char o[64],*q=o; q=buf_x16(q,d[16]); *q++=' '; q=buf_x16(q,d[17]); *q++=' '; q=buf_x16(q,d[18]);
    printf("speed: cpq min/max/avg=%s blocks=%u writer=%llu.%llu rd_win=%llu.%llu blk_B_us=%llu.%llu laps=%u giveup=%u windows=%u ok=%u\n",o,d[19],wr10/10,wr10%10,rd10/10,rd10%10,blk10/10,blk10%10,d[24],d[25],d[23],d[26]);
    fail|=!(d[16]==2480u&&d[17]==4000u&&d[18]==2900u&&d[19]==512u&&wr10==1310u&&rd10==873u&&blk10==1103u&&d[24]==17u&&d[25]==3u&&d[23]==9u&&d[26]==5u&&!strcmp(o,"155.0 250.0 181.2"));
  }
  u8 r2[16+8+128+16]={0}; /* no diag block: same length buffer, zero bytes where the diag would be */
  for(int i=0;i<16;i++)r2[152+i]=(tw[i/4]>>(8*(i%4)))&255;
  L=sizeof r2; rc=m7_strip_trailer(0,&L,r2);
  printf("nodiag: rc=%d len=%u (expect 0 152) n=%u (expect 1)\n",rc,L,g_dg_n); fail|=!(rc==0&&L==152&&g_dg_n==1);}
 /* fix35: raw cs reply = info(16) + raw q(8) + diag(128) + trailer(16, bit26 set); strip, then expand exactly as s2_recv_inner does: len 16+8 -> 16+16, bytes = lut doubled */
 {u8 r[16+8+128+16+16]={0}; u32 tw[4]={M7_TRAILER_MAGIC,CS_TR_RAW|CS_TR_REUSED,0,0}; u32 dg[32]={CS_DG_MAGIC,3u|(1u<<8),0};
  int8_t q[8]={-127,-1,0,1,127,5,-60,60}; for(int i=0;i<8;i++)r[16+i]=(u8)q[i];
  for(int i=0;i<128;i++)r[24+i]=(dg[i/4]>>(8*(i%4)))&255;
  for(int i=0;i<16;i++)r[152+i]=(tw[i/4]>>(8*(i%4)))&255;
  u32 L=152+16, max_len=sizeof r; g_cs_raw_pending=0; int rc=m7_strip_trailer(0,&L,r); int ok=(rc==0&&L==24&&g_cs_raw_pending);
  if(ok){u32 n=L-16; if(16+2*n>max_len) ok=0; else {cs_expand_inplace(r+16,n); L=16+2*n;}}
  for(int i=0;i<8&&ok;i++){u8 v=(u8)cs_lut[q[i]+127]; if(r[16+2*i]!=v||r[17+2*i]!=v) ok=0;}
  printf("raw cs: rc=%d len=%u (expect 0 32) expanded ok=%d\n",rc,L,ok); fail|=!(ok&&L==32);}
 printf(fail?"FAIL\n":"PASS\n"); return fail;}
