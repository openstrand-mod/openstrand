// Static: rip-relative disp32 references to target RVAs in ds.exe code sections. Usage: DS_EXE=<path of ds.exe> xref RVA...
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
int main(int c,char**v){const char*e=getenv("DS_EXE");if(!e){fprintf(stderr,"set DS_EXE to the game executable\n");return 1;}FILE*f=fopen(e,"rb");fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
uint8_t*d=malloc(n);fread(d,1,n,f);uint32_t pe=*(uint32_t*)(d+0x3c);int ns=*(uint16_t*)(d+pe+6),so=*(uint16_t*)(d+pe+20);
for(int i=0;i<ns;i++){uint8_t*o=d+pe+24+so+40*i;uint32_t va=*(uint32_t*)(o+12),rs=*(uint32_t*)(o+16),rp=*(uint32_t*)(o+20),ch=*(uint32_t*)(o+36);
 if(!(ch&0x20000000))continue;
 for(uint32_t j=0;j+4<rs;j++){int32_t r=*(int32_t*)(d+rp+j);int64_t b=(int64_t)va+j+r;
  for(int a=1;a<c;a++){int64_t t=strtoll(v[a],0,16);int64_t k=t-b;if(k==4||k==5||k==8)printf("%llx ref %x tail %d\n",(long long)t,va+j,(int)k);}}}
return 0;}
