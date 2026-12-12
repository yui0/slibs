/* Oracle probe for libaom.so.3 (real or cats-codec): ./aprobe LIB.so file.ivf 22 ALLOW_LOWBITDEPTH; compare outputs (stride/sz differ by design). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dlfcn.h>
typedef struct { const char *name; void *iface; int err; const char *err_detail; long init_flags; const void *config; void *priv; } Ctx;
typedef struct { unsigned threads,w,h,allow_lowbitdepth; } DecCfg;
typedef struct { int fmt, cp, tc, mc, monochrome, csp, range; unsigned w,h,bit_depth,d_w,d_h,r_w,r_h,xcs,ycs; unsigned char*planes[3]; int stride[3]; size_t sz; int bps, tid, sid; void*user_priv; unsigned char*img_data; int owner, selfa; void*fb_priv; } Img;
int main(int argc,char**argv){
  void*h=dlopen(argv[1],RTLD_NOW); if(!h){puts(dlerror());return 1;}
  const char*(*vs)(void)=dlsym(h,"aom_codec_version_str"); printf("ver %s %d\n",vs(),((int(*)(void))dlsym(h,"aom_codec_version"))());
  void*(*dx)(void)=dlsym(h,"aom_codec_av1_dx");
  int (*init)(Ctx*,void*,DecCfg*,long,int)=dlsym(h,"aom_codec_dec_init_ver");
  int (*dec)(Ctx*,const uint8_t*,size_t,void*)=dlsym(h,"aom_codec_decode");
  Img*(*get)(Ctx*,void**)=dlsym(h,"aom_codec_get_frame");
  const char*(*in)(void*)=dlsym(h,"aom_codec_iface_name");
  int abi=argc>3?atoi(argv[3]):15;
  Ctx c; memset(&c,0,sizeof c); DecCfg cfg={0,0,0,atoi(argc>4?argv[4]:"0")};
  int r=init(&c,dx(),&cfg,0,abi); printf("iface '%s' init %d name '%s'\n",in(dx()),r,c.name);
  FILE*f=fopen(argv[2],"rb"); uint8_t hd[32]; fread(hd,1,32,f); int nf=0;
  for(;;){ uint8_t fh[12]; if(fread(fh,1,12,f)!=12)break; uint32_t sz=fh[0]|fh[1]<<8|fh[2]<<16|(uint32_t)fh[3]<<24; uint8_t*p=malloc(sz); fread(p,1,sz,f);
    r=dec(&c,p,sz,(void*)(intptr_t)(nf+100)); void*it=NULL; Img*im=get(&c,&it); int n=0;
    while(im){ n++; printf("f%d dec %d fmt %x cp %d tc %d mc %d mono %d csp %d range %d w %u h %u bd %u d %ux%u r %ux%u shift %u %u stride %d %d %d sz %zu bps %d tid %d sid %d up %ld own %d self %d\n",nf,r,im->fmt,im->cp,im->tc,im->mc,im->monochrome,im->csp,im->range,im->w,im->h,im->bit_depth,im->d_w,im->d_h,im->r_w,im->r_h,im->xcs,im->ycs,im->stride[0],im->stride[1],im->stride[2],im->sz,im->bps,im->tid,im->sid,(long)im->user_priv,im->owner,im->selfa);
      unsigned long long hh=1469598103934665603ull; int bp=(im->fmt&0x800)?2:1;
      for(int pl=0;pl<3;pl++){unsigned pw=pl?(im->d_w+im->xcs)>>im->xcs:im->d_w, ph=pl?(im->d_h+im->ycs)>>im->ycs:im->d_h; for(unsigned y=0;y<ph;y++)for(unsigned x=0;x<pw*bp;x++)hh=(hh^im->planes[pl][(size_t)y*im->stride[pl]+x])*1099511628211ull;}
      printf("hash %016llx\n",hh); im=get(&c,&it);}
    if(!n) printf("f%d dec %d no frame\n",nf,r);
    free(p); nf++; if(nf>=6)break;}
  return 0;}
