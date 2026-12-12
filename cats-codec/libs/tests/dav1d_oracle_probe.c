/* Oracle probe: dlopen()s a libdav1d.so.7 (real or cats-codec) and prints decoded-frame hashes for an IVF file.
 * cc -o probe dav1d_oracle_probe.c -ldl; ./probe LIB.so file.ivf  -- diff the output of the real and cats libraries. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dlfcn.h>
#include <stddef.h>
typedef struct { const uint8_t *data; struct Dav1dRef *ref; } UD;
typedef struct { int64_t timestamp, duration, offset; size_t size; UD user_data; } Props;
typedef struct { const uint8_t *data; size_t sz; struct Dav1dRef *ref; Props m; } Data;
typedef struct { void *cookie; int (*a)(void*,void*); void (*r)(void*,void*); } Alloc;
typedef struct { void *cookie; void *cb; } Logger;
typedef struct { int n_threads, max_frame_delay, apply_grain, operating_point, all_layers; unsigned frame_size_limit; Alloc allocator; Logger logger; int strict, invis, inloop, dtype; uint8_t reserved[16]; } Settings;
typedef struct { void *seq, *frm; void *data[3]; ptrdiff_t stride[2]; int w,h,layout,bpc; Props m; void *cll,*md,*t35; uintptr_t reserved[4]; void *refs[5]; uintptr_t rr[4]; void *ref; void *alloc_data; } Pic;
int main(int argc,char**argv){
  void*h=dlopen(argv[1],RTLD_NOW); if(!h){puts(dlerror());return 1;}
  int (*ver)(void)=dlsym(h,"dav1d_version_api"); printf("api %x sizeof Settings %zu Pic %zu Data %zu\n",ver?ver():0,sizeof(Settings),sizeof(Pic),sizeof(Data));
  void (*defs)(Settings*)=dlsym(h,"dav1d_default_settings"); int (*open)(void**,Settings*)=dlsym(h,"dav1d_open");
  int (*send)(void*,Data*)=dlsym(h,"dav1d_send_data"); int (*get)(void*,Pic*)=dlsym(h,"dav1d_get_picture");
  uint8_t*(*dcreate)(Data*,size_t)=dlsym(h,"dav1d_data_create");
  Settings s; memset(&s,0xcc,sizeof s); defs(&s);
  printf("defaults: thr %d delay %d grain %d op %d all %d lim %u strict %d invis %d inloop %d dtype %d alloc %p %p\n",s.n_threads,s.max_frame_delay,s.apply_grain,s.operating_point,s.all_layers,s.frame_size_limit,s.strict,s.invis,s.inloop,s.dtype,(void*)s.allocator.a,(void*)s.allocator.r);
  s.n_threads=1; void*c; printf("open %d\n",open(&c,&s));
  FILE*f=fopen(argv[2],"rb"); uint8_t hd[32]; fread(hd,1,32,f); int nf=0;
  for(;;){ uint8_t fh[12]; if(fread(fh,1,12,f)!=12)break; uint32_t sz=fh[0]|fh[1]<<8|fh[2]<<16|(uint32_t)fh[3]<<24; Data d; memset(&d,0,sizeof d); uint8_t*p=dcreate(&d,sz); fread(p,1,sz,f); d.m.timestamp=nf;
    int r=send(c,&d); Pic pic; memset(&pic,0,sizeof pic); int g=get(c,&pic); printf("frame %d send %d get %d w %d h %d layout %d bpc %d stride %td %td seq %p frm %p ts %lld\n",nf,r,g,pic.w,pic.h,pic.layout,pic.bpc,pic.stride[0],pic.stride[1],pic.seq,pic.frm,(long long)pic.m.timestamp);
    if(0){ int*q=pic.seq; printf("seq:");for(int i=0;i<24;i++)printf(" %d",q[i]);printf("\nseq tail:");for(int i=24;i<40;i++)printf(" %d",q[i]);
      q=pic.frm; printf("\nfrm:");for(int i=0;i<12;i++)printf(" %d",q[i]);puts(""); 
      // find frame_type: print nonzero ints in first 600 ints
      printf("frm nonzero:"); for(int i=0;i<700;i++) if(q[i]) printf(" [%d]=%d",i,q[i]); puts(""); }
    if(!g){ unsigned long long hh=1469598103934665603ull; int bp=pic.bpc>8?2:1; int cw=(pic.w+1)/2,chh=(pic.h+1)/2; for(int y=0;y<pic.h;y++)for(int x=0;x<pic.w*bp;x++)hh=(hh^((uint8_t*)pic.data[0])[y*pic.stride[0]+x])*1099511628211ull; if(pic.layout){for(int p=1;p<3;p++)for(int y=0;y<chh;y++)for(int x=0;x<cw*bp;x++)hh=(hh^((uint8_t*)pic.data[p])[y*pic.stride[1]+x])*1099511628211ull;} printf("hash %016llx\n",hh);}
    nf++; if(nf>=400)break;}
  return 0;}
