#include <stdio.h>
#include "cats_jxl.h"
int main(int c,char**v){FILE*f=fopen(v[1],"rb");fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);uint8_t*d=malloc(n);fread(d,1,n,f);fclose(f);
 uint32_t w,h;uint8_t*px;int rc=cjd_decode(d,n,&w,&h,&px);
 if(rc){printf("rc=%d\n",rc);return 1;}
 FILE*r=fopen(v[2],"rb");uint8_t*ref=malloc((size_t)w*h*4);if(fread(ref,1,(size_t)w*h*4,r)!=(size_t)w*h*4){printf("short ref\n");return 1;}
 double s=0;int mx=0;size_t ex=0;for(size_t i=0;i<(size_t)w*h*4;i++){int dd=abs((int)ref[i]-(int)px[i]);s+=dd;if(dd>mx)mx=dd;if(!dd)ex++;}
 printf("mean %.3f max %d exact %.3f\n",s/((size_t)w*h*4),mx,(double)ex/((size_t)w*h*4));
 if(c>3){FILE*o=fopen(v[3],"wb");fwrite(px,1,(size_t)w*h*4,o);fclose(o);}
 return 0;}
