/* replay_ag.c - replay real goggles IQ dumps through the fix9 decoder copy with AnalG3N despiker / post-filter on/off and score.
 * Window handling copied from ../replay.c (slot by rms, DC, rms gate, strided process). Fresh decoder per dump, 2 windows, 2nd scored.
 * usage: replay_ag ds=0|1 pp=0|1 [ppm=PREFIX] dump.bin ...    prints one TSV row per dump.
 * score columns: spk_pre/spk_post = cmb.spikes() run counts (thr 2.0 rad, |d[n]-(d[n-2]+d[n+2])/2|) on the demod stream
 * before/after the despiker (same def as sim/combine/cmb.py spikes); mods = samples the despiker replaced;
 * lln_y/lln_u/lln_v = rms of X[y]-(X[y-1]+X[y+1])/2 over the 640x360 picture rows 8..351 (line-to-line noise);
 * badrows = rows with luma lln > 12. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../fm_cvbs_demod_fix32.h"
extern volatile int ag_despike_on; extern int ag_chaos_thr; extern unsigned long ag_n, ag_cap; extern float *ag_pre, *ag_post;
void analg3n_pp_frame(uint32_t *px); int analg3n_pp_chaos_rows(void);
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+1e-9*t.tv_nsec; }
static int spikes(const float *v, unsigned long n){
	int runs=0, prev=0;
	for(unsigned long i=2;i+2<n;i++){ int t=fabsf(v[i]-0.5f*(v[i-2]+v[i+2]))>2.0f; if(t&&!prev)runs++; prev=t; }
	return runs;
}
static void yuv(uint32_t p,double*y,double*u,double*v){ double r=(p>>16)&255,g=(p>>8)&255,b=p&255; *y=0.299*r+0.587*g+0.114*b; *u=b-*y; *v=r-*y; }
static void lln(const uint32_t*px,double*ly,double*lu,double*lv,int*bad){
	double sy=0,su=0,sv=0; long n=0; *bad=0;
	for(int y=8;y<352;y++){ double ry=0; for(int x=8;x<632;x++){ double a[3],b[3],c[3];
		yuv(px[y*640+x],a,a+1,a+2); yuv(px[(y-1)*640+x],b,b+1,b+2); yuv(px[(y+1)*640+x],c,c+1,c+2);
		double dy=a[0]-0.5*(b[0]+c[0]),du=a[1]-0.5*(b[1]+c[1]),dv=a[2]-0.5*(b[2]+c[2]);
		sy+=dy*dy; su+=du*du; sv+=dv*dv; ry+=dy*dy; n++; }
		if(sqrt(ry/624)>12)(*bad)++; }
	*ly=sqrt(sy/n); *lu=sqrt(su/n); *lv=sqrt(sv/n);
}
int main(int argc,char**argv){
	int ds=0,pp=0; const char*ppm=0; ag_cap=400000; ag_pre=malloc(ag_cap*4); ag_post=malloc(ag_cap*4);
	static uint32_t px[640*360];
	for(int a=1;a<argc;a++){
		if(!strncmp(argv[a],"ds=",3)){ds=atoi(argv[a]+3);continue;}
		if(!strncmp(argv[a],"pp=",3)){pp=atoi(argv[a]+3);ag_chaos_thr=(pp==2)?100000:52;continue;}
		if(!strncmp(argv[a],"ppm=",4)){ppm=argv[a]+4;continue;}
		FILE*f=fopen(argv[a],"rb"); if(!f){perror(argv[a]);return 1;}
		fseek(f,0,SEEK_END); long nb=ftell(f); fseek(f,0,SEEK_SET); int16_t*s=malloc(nb); if(fread(s,1,nb,f)!=(size_t)nb)return 1; fclose(f);
		uint32_t npairs=nb/8; fm_cvbs_demod_t*d=calloc(1,sizeof*d); fm_cvbs_init(d,15360000u,1); ag_despike_on=ds;
		double tdec=0; int ok=0; unsigned long nsamp=0; int spre=0,spost=0; unsigned long mods=0;
		for(int r=0;r<2;r++){
			uint32_t stride=npairs/4096; if(!stride)stride=1; uint32_t nm=npairs/stride; if(nm>4096)nm=4096;
			int64_t si[2]={0,0},sq[2]={0,0};
			for(uint32_t j=0;j<nm;j++){uint32_t i=j*stride; for(int u=0;u<2;u++){si[u]+=s[4*i+2*u]; sq[u]+=s[4*i+2*u+1];}}
			int32_t mi[2],mq[2]; double e[2]={0,0};
			for(int u=0;u<2;u++){mi[u]=si[u]/(int64_t)nm; mq[u]=sq[u]/(int64_t)nm;}
			for(uint32_t j=0;j<nm;j++){uint32_t i=j*stride; for(int u=0;u<2;u++){double di=s[4*i+2*u]-mi[u],dq=s[4*i+2*u+1]-mq[u]; e[u]+=di*di+dq*dq;}}
			double rms[2]={sqrt(e[0]*100.0/nm),sqrt(e[1]*100.0/nm)}; int u=rms[1]>rms[0]; unsigned off=u?2:0;
			if(rms[u]<80.0) break;
			ok=1; ag_n=0; unsigned long mods0=d->ag_mods; uint32_t h0=d->hsync_count;
			double t0=now(); fm_cvbs_discontinuity(d); fm_cvbs_process_i16_strided(d,s+off,npairs,4,mi[u],mq[u]); tdec=now()-t0;
			nsamp=npairs; spre=spost=0; mods=d->ag_mods-mods0;
			spre=spikes(ag_pre,ag_n); spost=spikes(ag_post,ag_n); (void)h0;
		}
		const char*nmx=strrchr(argv[a],'/')?strrchr(argv[a],'/')+1:argv[a];
		if(!ok){ printf("%s\tGATED\n",nmx); free(s); free(d); continue; }
		memset(px,0,sizeof px); fm_cvbs_blit_640x360(d,px,640);
		double tpp=0; int chaos=0;
		if(pp){ double t0=now(); for(int k=0;k<5;k++) analg3n_pp_frame(px), (k<4? (void)fm_cvbs_blit_640x360(d,px,640):(void)0); tpp=(now()-t0)/5; chaos=analg3n_pp_chaos_rows(); }
		double ly,lu,lv; int bad; lln(px,&ly,&lu,&lv,&bad);
		if(ppm){ char fn[600]; snprintf(fn,sizeof fn,"%s_%s.ppm",ppm,nmx); FILE*o=fopen(fn,"wb"); fprintf(o,"P6\n640 360\n255\n"); for(int i=0;i<640*360;i++){fputc(px[i]>>16,o);fputc(px[i]>>8,o);fputc(px[i],o);} fclose(o); }
		printf("%s\tds=%d\tpp=%d\tspk_pre=%d\tspk_post=%d\tmods=%lu\tlln_y=%.2f\tlln_u=%.2f\tlln_v=%.2f\tbadrows=%d\tchaosrows=%d\tclr=%d\tburst=%.1f\tdec_ms=%.1f\tpp_ms=%.2f\n",
			nmx,ds,pp,spre,spost,mods,ly,lu,lv,bad,chaos,d->color_locked,d->last_burst_amp,tdec*1e3,tpp*1e3);
		free(s); free(d);
	}
	return 0;
}
