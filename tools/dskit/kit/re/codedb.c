// Static code database builder for a PE64 image (Death Stranding ds.exe).
// Usage: codedb IMAGE.exe OUT.sqlite [--frame]
// Linear disassembly of every .pdata function (plus code gaps), records into SQLite:
// functions, calls (direct call/jmp rel), refs (every rip-relative operand), icalls
// (call/jmp [reg+disp]), consts (large immediates), strings (ASCII/UTF-16), strrefs,
// dptr (data pointers to function starts / strings), vtables + vslots, mem (every [base+index*scale+disp] operand with a
// nonzero displacement: member accesses; rsp-based frame accesses only with --frame; rbp-based ones always, flagged frame=1 when the function's rbp is a frame pointer), jtab (MSVC/clang switch jump
// tables: case -> target) and functions.stub (bare ret / xor eax,eax;ret / mov al,1;ret stubs). All addresses are RVAs.
// Build: see codedb.py (links capstone x86 + sqlite3). Static analysis only; never runs the game.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sqlite3.h>
#include <capstone/capstone.h>

typedef struct { uint32_t start, end, unwind, parent, handler; uint8_t flags, prolog, frame, kind; } Func; // kind 0 pdata,1 chunk,2 gap
typedef struct { uint32_t rva, nbytes; uint8_t enc; } Str;

static uint8_t *img; static uint32_t imgsize;
static uint64_t imagebase;
static uint32_t text_va, text_end;
static struct { uint32_t va, vs; int code; char name[9]; } sec[32]; static int nsec;
static Func *F; static size_t nF, capF;
static Str *S; static size_t nS, capS;

static void addF(Func f){ if(nF==capF){capF=capF?capF*2:200000;F=realloc(F,capF*sizeof(Func));} F[nF++]=f; }
static int cmpF(const void*a,const void*b){uint32_t x=((Func*)a)->start,y=((Func*)b)->start;return x<y?-1:x>y;}
static long findF(uint32_t rva){ // index of function containing rva or -1
  long lo=0,hi=(long)nF-1,r=-1; while(lo<=hi){long m=(lo+hi)/2; if(F[m].start<=rva){r=m;lo=m+1;}else hi=m-1;}
  if(r>=0 && rva<F[r].end) return r; return -1; }
static long findFstart(uint32_t rva){ long i=findF(rva); return (i>=0&&F[i].start==rva)?i:-1; }
static long findS(uint32_t rva){ long lo=0,hi=(long)nS-1,r=-1; while(lo<=hi){long m=(lo+hi)/2; if(S[m].rva<=rva){r=m;lo=m+1;}else hi=m-1;}
  if(r>=0 && rva<S[r].rva+S[r].nbytes) return r; return -1; }
static int cmpu32(const void*a,const void*b){uint32_t x=*(uint32_t*)a,y=*(uint32_t*)b;return x<y?-1:x>y;}
static int cmpS(const void*a,const void*b){uint32_t x=((Str*)a)->rva,y=((Str*)b)->rva;return x<y?-1:x>y;}
static int in_data(uint32_t rva){ for(int i=0;i<nsec;i++) if(!sec[i].code && rva>=sec[i].va && rva<sec[i].va+sec[i].vs) return 1; return 0; }

static int want_frame;
static const char* const REGN[16][5]={{"rax","eax","ax","al","ah"},{"rcx","ecx","cx","cl","ch"},{"rdx","edx","dx","dl","dh"},{"rbx","ebx","bx","bl","bh"},
  {"rsp","esp","sp","spl",0},{"rbp","ebp","bp","bpl",0},{"rsi","esi","si","sil",0},{"rdi","edi","di","dil",0},
  {"r8","r8d","r8w","r8b",0},{"r9","r9d","r9w","r9b",0},{"r10","r10d","r10w","r10b",0},{"r11","r11d","r11w","r11b",0},
  {"r12","r12d","r12w","r12b",0},{"r13","r13d","r13w","r13b",0},{"r14","r14d","r14w","r14b",0},{"r15","r15d","r15w","r15b",0}};
static int8_t regc[1024]; // 0 = not computed, 1 = not a general register, else canonical number + 2
static int canon(csh cs,unsigned reg){ // 0..15 (rax..r15, any width), -1 for none/other
  if(!reg||reg>=1024) return -1;
  if(!regc[reg]){ const char*n=cs_reg_name(cs,reg); int r=-1; if(n) for(int i=0;i<16&&r<0;i++) for(int k=0;k<5;k++) if(REGN[i][k]&&!strcmp(REGN[i][k],n)){r=i;break;}
    regc[reg]=r<0?1:(int8_t)(r+2); }
  return regc[reg]-2<0?-1:regc[reg]-2; }
// bare stubs by their bytes: 1 void ret (also ret 0), 0x100+v returns the byte v (xor eax,eax = 0, mov al,1), 0x200 returns -1, 0x300 returns this (mov rax,rcx)
static int stub_kind(const uint8_t*b,uint32_t size){
  static const struct{uint8_t n;uint16_t k;uint8_t by[8];} P[]={{1,1,{0xc3}},{2,1,{0xf3,0xc3}},{3,1,{0xc2,0,0}},{3,0x100,{0x31,0xc0,0xc3}},{3,0x100,{0x33,0xc0,0xc3}},{3,0x100,{0x32,0xc0,0xc3}},
    {4,0x100,{0x48,0x31,0xc0,0xc3}},{4,0x100,{0x48,0x33,0xc0,0xc3}},{6,0x200,{0xb8,0xff,0xff,0xff,0xff,0xc3}},{4,0x200,{0x83,0xc8,0xff,0xc3}},
    {3,0x300,{0x8b,0xc1,0xc3}},{4,0x300,{0x48,0x8b,0xc1,0xc3}}};
  for(unsigned i=0;i<sizeof P/sizeof P[0];i++) if(size==P[i].n&&!memcmp(b,P[i].by,P[i].n)) return P[i].k;
  if(size==3&&b[0]==0xb0&&b[2]==0xc3) return 0x100+b[1];
  if(size==6&&b[0]==0xb8&&b[5]==0xc3&&b[2]==0&&b[3]==0&&b[4]==0) return 0x100+b[1];
  return 0; }
typedef struct { uint32_t addr; uint16_t id; uint8_t size, nops; cs_x86_op op[3]; } Hist;
#define NH 24
static void die(const char*m){fprintf(stderr,"codedb: %s\n",m);exit(1);}
#define SQ(db,sql) do{char*e=0; if(sqlite3_exec(db,sql,0,0,&e)){fprintf(stderr,"sqlite: %s\n  %s\n",e,sql);exit(1);}}while(0)
static sqlite3_stmt* prep(sqlite3*db,const char*s){sqlite3_stmt*st; if(sqlite3_prepare_v2(db,s,-1,&st,0)){fprintf(stderr,"prep: %s\n",sqlite3_errmsg(db));exit(1);} return st;}
static void stepreset(sqlite3_stmt*st){ if(sqlite3_step(st)!=SQLITE_DONE){fprintf(stderr,"step: %s\n",sqlite3_errmsg(sqlite3_db_handle(st)));exit(1);} sqlite3_reset(st); }

static int is_pad(const cs_insn*i){ return i->id==X86_INS_INT3 || i->id==X86_INS_NOP || !strcmp(i->mnemonic,"nop") || !strcmp(i->mnemonic,"fnop"); }
static int is_term(const cs_insn*i){ return i->id==X86_INS_RET||i->id==X86_INS_JMP||i->id==X86_INS_INT3||i->id==X86_INS_UD2; }


// Switch jump tables, looked for at every `jmp reg` in the last NH instructions of the same function chunk:
//   MSVC   mov r32,[B+I*4+T] ; add r64,B ; jmp r64      (B = image base, T = table of 32-bit RVAs)
//   clang  lea Rt,[rip+T] ; movsxd r64,[Rt+I*4] ; add r64,Rt ; jmp r64   (entries relative to T)
//   either one behind a byte index table: movzx I,byte [B+X+T2] first (kind 2/3, case = index into the byte table)
// The count comes from the nearest `cmp reg,N ; ja/jae` (case value = index + the bias of a sub/add/lea before it).
// Every entry must land inside the same root function, or the table is not recorded. Returns the entries stored.
static int ent_ok(uint32_t t,uint32_t root){ if(t>=imgsize) return 0; long i=findF(t); return i>=0&&F[i].parent==root; }
static int jtab_try(csh cs,Hist*h,int n,uint32_t jaddr,uint32_t root,int jreg,sqlite3_stmt*sJ){
  int li=-1,kind=0,rel=0; uint32_t T=0;
  for(int i=n-1;i>=0&&li<0;i--){ Hist*x=&h[i];
    if(x->nops<2||x->op[1].type!=X86_OP_MEM||x->op[0].type!=X86_OP_REG) continue;
    cs_x86_op*m=&x->op[1];
    if(x->id==X86_INS_MOV&&x->op[0].size==4&&m->mem.index&&m->mem.scale==4&&m->mem.base&&m->mem.base!=X86_REG_RIP&&m->mem.disp>0&&(uint64_t)m->mem.disp<imgsize){
      li=i; T=(uint32_t)m->mem.disp; rel=0; }
    else if(x->id==X86_INS_MOVSXD&&m->mem.index&&m->mem.scale==4&&m->mem.base&&m->mem.base!=X86_REG_RIP){
      int bc=canon(cs,m->mem.base);
      for(int k=i-1;k>=0;k--){ Hist*y=&h[k]; if(y->nops<2||y->op[0].type!=X86_OP_REG||canon(cs,y->op[0].reg)!=bc) continue;
        if(y->id==X86_INS_LEA&&y->op[1].type==X86_OP_MEM&&y->op[1].mem.base==X86_REG_RIP&&!y->op[1].mem.index){
          int64_t t=(int64_t)y->addr+y->size+y->op[1].mem.disp+m->mem.disp; if(t>0&&t<(int64_t)imgsize){ li=i; T=(uint32_t)t; rel=1; } }
        break; } } }
  if(li<0) return 0;
  int hasadd=0; for(int k=li+1;k<n;k++) if(h[k].id==X86_INS_ADD&&h[k].nops>=2&&h[k].op[0].type==X86_OP_REG&&canon(cs,h[k].op[0].reg)==jreg) hasadd=1;
  if(!hasadd) return 0;
  int ireg=canon(cs,h[li].op[1].mem.index), byt=0; uint32_t D2=0;
  for(int k=li-1;k>=0;k--){ Hist*y=&h[k]; if(y->nops<1||y->op[0].type!=X86_OP_REG||canon(cs,y->op[0].reg)!=ireg) continue;
    if(y->id==X86_INS_MOVZX&&y->nops>=2&&y->op[1].type==X86_OP_MEM&&y->op[1].mem.scale==1&&y->op[1].mem.base&&y->op[1].mem.index&&y->op[1].mem.disp>0
       &&(uint64_t)y->op[1].mem.disp<imgsize&&y->op[1].size==1){ byt=1; D2=(uint32_t)y->op[1].mem.disp; }
    break; }
  int cnt=-1; int64_t bias=0;
  for(int k=n-1;k>=0;k--){ Hist*y=&h[k];
    if(y->id==X86_INS_CMP&&y->nops>=2&&y->op[0].type==X86_OP_REG&&y->op[1].type==X86_OP_IMM&&k+1<n&&(h[k+1].id==X86_INS_JA||h[k+1].id==X86_INS_JAE)){
      int64_t v=y->op[1].imm; if(v<0||v>4096) break; cnt=(int)v+(h[k+1].id==X86_INS_JA?1:0);
      int cr=canon(cs,y->op[0].reg);
      for(int q=k-1;q>=0;q--){ Hist*z=&h[q]; if(z->nops<2||z->op[0].type!=X86_OP_REG||canon(cs,z->op[0].reg)!=cr) continue;
        if(z->id==X86_INS_SUB&&z->op[1].type==X86_OP_IMM) bias=z->op[1].imm;
        else if(z->id==X86_INS_ADD&&z->op[1].type==X86_OP_IMM&&z->op[1].imm<0) bias=-z->op[1].imm;
        else if(z->id==X86_INS_LEA&&z->op[1].type==X86_OP_MEM&&z->op[1].mem.base&&z->op[1].mem.base!=X86_REG_RIP&&!z->op[1].mem.index&&z->op[1].mem.disp<0) bias=-z->op[1].mem.disp;
        break; }
      break; } }
  if(cnt<2||cnt>4096){ if(cnt>=0||byt) return 0; }
  static uint32_t tg[4100]; int ok=0, lim=cnt>=0?cnt:256;
  if(T+4ull*(byt?256:lim)>imgsize&&!byt) return 0;
  for(int k=0;k<lim;k++){
    uint32_t b=k; if(byt){ if(D2+k>=imgsize) break; b=img[D2+k]; }
    if(T+4ull*b+4>imgsize) break;
    uint32_t e=*(uint32_t*)(img+T+4ull*b); uint32_t t=rel?(uint32_t)(T+(int32_t)e):e;
    if(!ent_ok(t,root)) break; tg[ok++]=t; }
  if(cnt>=0?ok!=cnt:ok<2) return 0;
  for(int k=0;k<ok;k++){ sqlite3_bind_int(sJ,1,jaddr);sqlite3_bind_int(sJ,2,root);sqlite3_bind_int64(sJ,3,byt?D2:T);sqlite3_bind_int(sJ,4,k);
    sqlite3_bind_int64(sJ,5,k+bias);sqlite3_bind_int(sJ,6,tg[k]);sqlite3_bind_int(sJ,7,rel+2*byt);if(byt)sqlite3_bind_int64(sJ,8,T);else sqlite3_bind_null(sJ,8);stepreset(sJ); }
  return ok; }

// Is operand o of this instruction a store destination? Capstone reports the memory operand of vmovss/vmovaps/... stores as READ,
// so the mov family (and the other store-only forms) is classified by operand position: memory in operand 0 = written.
static int store_form(const char*m,int nops){
  if(nops<2&&strncmp(m,"set",3)&&strncmp(m,"stos",4)) return 0;
  return !strncmp(m,"mov",3)||!strncmp(m,"vmov",4)||!strncmp(m,"vmaskmov",8)||!strncmp(m,"vpmaskmov",9)||!strncmp(m,"vextract",8)
    ||!strncmp(m,"vpextr",6)||!strncmp(m,"pextr",5)||!strcmp(m,"extractps")||!strcmp(m,"vextractps")||!strncmp(m,"stos",4)||!strncmp(m,"set",3)
    ||!strncmp(m,"vcompress",9)||!strncmp(m,"vpcompress",10)||!strncmp(m,"vpscatter",9)||!strncmp(m,"vscatter",8); }

int main(int argc,char**argv){
  if(argc<3) die("usage: codedb IMAGE OUT.sqlite [--frame]");
  for(int i=3;i<argc;i++) if(!strcmp(argv[i],"--frame")) want_frame=1;
  clock_t t0=clock();
  FILE*fp=fopen(argv[1],"rb"); if(!fp) die("cannot open image");
  fseek(fp,0,SEEK_END); long fsz=ftell(fp); rewind(fp);
  uint8_t*raw=malloc(fsz); if(fread(raw,1,fsz,fp)!=(size_t)fsz) die("read"); fclose(fp);
  if(raw[0]!='M'||raw[1]!='Z') die("not a PE");
  uint32_t pe=*(uint32_t*)(raw+0x3c); if(memcmp(raw+pe,"PE\0\0",4)) die("bad PE signature");
  int ns=*(uint16_t*)(raw+pe+6), so=*(uint16_t*)(raw+pe+20); uint8_t*opt=raw+pe+24;
  if(*(uint16_t*)opt!=0x20b) die("not PE32+");
  imagebase=*(uint64_t*)(opt+24); imgsize=*(uint32_t*)(opt+56);
  uint32_t pd_rva=*(uint32_t*)(opt+112+3*8), pd_size=*(uint32_t*)(opt+112+3*8+4);
  img=calloc(imgsize+16,1);
  uint64_t fnv=1469598103934665603ULL; for(long i=0;i<fsz;i+=7) {fnv^=raw[i];fnv*=1099511628211ULL;}
  for(int i=0;i<ns&&i<32;i++){ uint8_t*o=raw+pe+24+so+40*i; uint32_t vs=*(uint32_t*)(o+8),va=*(uint32_t*)(o+12),rs=*(uint32_t*)(o+16),rp=*(uint32_t*)(o+20),ch=*(uint32_t*)(o+36);
    memcpy(sec[nsec].name,o,8); sec[nsec].name[8]=0; sec[nsec].va=va; sec[nsec].vs=vs; sec[nsec].code=(ch&0x20000000)!=0;
    if(rs>vs) rs=vs; if(va+rs>imgsize) rs=imgsize>va?imgsize-va:0; if(rp+rs>fsz) rs=fsz>rp?fsz-rp:0; memcpy(img+va,raw+rp,rs);
    int skip=!strcmp(sec[nsec].name,".pdata")||!strcmp(sec[nsec].name,".reloc")||!strcmp(sec[nsec].name,".rsrc");
    if(sec[nsec].code){ if(!text_end){text_va=va;} text_end=va+vs; } else if(skip) sec[nsec].vs=0; // vs=0: not scanned as data
    nsec++; }
  free(raw);
  if(!text_end) die("no code section");

  // 1. functions from .pdata
  uint32_t np=pd_size/12; if(pd_rva+pd_size>imgsize) die("bad pdata");
  for(uint32_t i=0;i<np;i++){ uint32_t*e=(uint32_t*)(img+pd_rva+12*i); if(!e[0]) continue;
    Func f={e[0],e[1],e[2],e[0],0,0,0,0,0};
    if(f.unwind && f.unwind+4<imgsize){ uint8_t*u=img+(f.unwind&~1u); f.flags=u[0]>>3; f.prolog=u[1]; f.frame=u[3]&0xf;
      uint32_t after=(f.unwind&~1u)+4+2*((u[2]+1u)&~1u);
      if(after+12<=imgsize){ if(f.flags&4){ f.kind=1; f.parent=*(uint32_t*)(img+after);} else if(f.flags&3){ f.handler=*(uint32_t*)(img+after);} } }
    addF(f); }
  qsort(F,nF,sizeof(Func),cmpF);
  for(size_t i=0;i<nF;i++) for(int g=0;g<16&&F[i].kind==1;g++){ long p=findFstart(F[i].parent); if(p<0||F[p].kind!=1) break; F[i].parent=F[p].parent; }
  size_t npdata=nF;

  // 2. code gaps not covered by pdata
  csh cs; if(cs_open(CS_ARCH_X86,CS_MODE_64,&cs)) die("cs_open");
  cs_option(cs,CS_OPT_DETAIL,CS_OPT_ON);
  cs_insn*ins=cs_malloc(cs);
  uint32_t cur=text_va; size_t ngap=0;
  for(size_t k=0;k<=npdata;k++){ uint32_t gs=cur, ge=(k<npdata)?F[k].start:text_end; if(k<npdata){ if(F[k].end>cur) cur=F[k].end; }
    if(ge<=gs || gs<text_va) { continue; }
    if(ge>text_end) ge=text_end;
    uint32_t a=gs; int inch=0; uint32_t cs0=0; int prevterm=0;
    while(a<ge){ const uint8_t*p=img+a; size_t n=ge-a; uint64_t ad=imagebase+a;
      if(!cs_disasm_iter(cs,&p,&n,&ad,ins)){ if(!inch){ a++; continue;} a++; continue; }
      uint32_t isz=ins->size; int pad=is_pad(ins);
      if(!inch){ if(!pad){inch=1;cs0=a;prevterm=0;} }
      else if(ins->id==X86_INS_INT3 || (pad && prevterm)){ Func f={cs0,a,0,cs0,0,0,0,0,2}; addF(f); ngap++; inch=0; a+=isz; continue; }
      if(inch) prevterm=is_term(ins);
      a+=isz; }
    if(inch){ Func f={cs0,ge,0,cs0,0,0,0,0,2}; addF(f); ngap++; } }
  qsort(F,nF,sizeof(Func),cmpF);
  fprintf(stderr,"functions: %zu pdata + %zu gap chunks (%.1fs)\n",npdata,ngap,(double)(clock()-t0)/CLOCKS_PER_SEC);

  // 2b. split gap chunks at direct-call targets and data pointers that land inside them (functions without .pdata)
  { size_t cap=1<<20,nt=0; uint32_t*tg=malloc(cap*4);
    for(size_t fi=0;fi<nF;fi++){ Func*f=&F[fi]; uint32_t a=f->start;
      while(a<f->end){ const uint8_t*p=img+a; size_t n=f->end-a; uint64_t ad=imagebase+a;
        if(!cs_disasm_iter(cs,&p,&n,&ad,ins)){ a++; continue; } a+=ins->size;
        if(ins->id==X86_INS_CALL&&ins->detail->x86.op_count==1&&ins->detail->x86.operands[0].type==X86_OP_IMM){ uint64_t t=ins->detail->x86.operands[0].imm;
          if(t>=imagebase+text_va&&t<imagebase+text_end){ if(nt==cap){cap*=2;tg=realloc(tg,cap*4);} tg[nt++]=(uint32_t)(t-imagebase); } } } }
    for(int s=0;s<nsec;s++){ if(sec[s].code||!sec[s].vs) continue; uint32_t b=(sec[s].va+7)&~7u,e=sec[s].va+sec[s].vs; if(e>imgsize)e=imgsize;
      for(uint32_t i=b;i+8<=e;i+=8){ uint64_t v=*(uint64_t*)(img+i); if(v>=imagebase+text_va&&v<imagebase+text_end){ if(nt==cap){cap*=2;tg=realloc(tg,cap*4);} tg[nt++]=(uint32_t)(v-imagebase); } } }
    qsort(tg,nt,4,cmpu32);
    size_t n0=nF, nsplit=0;
    for(size_t fi=0;fi<n0;fi++){ if(F[fi].kind!=2) continue; uint32_t fs=F[fi].start, fe=F[fi].end;
      size_t lo=0,hi=nt; while(lo<hi){size_t m=(lo+hi)/2; if(tg[m]<=fs)lo=m+1; else hi=m;}
      uint32_t last=fs;
      for(size_t k=lo;k<nt&&tg[k]<fe;k++){ if(tg[k]==last) continue;
        if(last==fs) F[fi].end=tg[k]; else { Func pc={last,tg[k],0,last,0,0,0,0,2}; addF(pc); }
        last=tg[k]; nsplit++; }
      if(last!=fs){ Func pc={last,fe,0,last,0,0,0,0,2}; addF(pc); } }
    free(tg); qsort(F,nF,sizeof(Func),cmpF);
    fprintf(stderr,"gap chunks split at call/data targets: %zu splits (%.1fs)\n",nsplit,(double)(clock()-t0)/CLOCKS_PER_SEC); }

  // 3. strings in data sections
  for(int s=0;s<nsec;s++){ if(sec[s].code||!sec[s].vs) continue; uint32_t b=sec[s].va,e=b+sec[s].vs; if(e>imgsize) e=imgsize;
    for(uint32_t i=b;i<e;){ uint8_t c=img[i];
      if((c>=0x20&&c<0x7f)||c=='\t'||c=='\n'||c=='\r'){ uint32_t j=i; while(j<e&&((img[j]>=0x20&&img[j]<0x7f)||img[j]=='\t'||img[j]=='\n'||img[j]=='\r')) j++;
        if(j-i>=4 && j<e && img[j]==0){ if(nS==capS){capS=capS?capS*2:200000;S=realloc(S,capS*sizeof(Str));} S[nS++]=(Str){i,j-i,0}; }
        i=j+1; continue; }
      i++; }
    for(uint32_t i=(b+1)&~1u;i+1<e;){ if(img[i+1]==0&&((img[i]>=0x20&&img[i]<0x7f)||img[i]=='\t')){ uint32_t j=i; while(j+1<e&&img[j+1]==0&&((img[j]>=0x20&&img[j]<0x7f)||img[j]=='\t')) j+=2;
        if((j-i)/2>=4 && j+1<e && img[j]==0&&img[j+1]==0){ if(nS==capS){capS=capS?capS*2:200000;S=realloc(S,capS*sizeof(Str));} S[nS++]=(Str){i,j-i,1}; }
        i=j+2; } else i+=2; } }
  qsort(S,nS,sizeof(Str),cmpS);
  fprintf(stderr,"strings: %zu (%.1fs)\n",nS,(double)(clock()-t0)/CLOCKS_PER_SEC);

  // database
  char tmp[4096]; snprintf(tmp,sizeof tmp,"%s.tmp",argv[2]); remove(tmp);
  sqlite3*db; if(sqlite3_open(tmp,&db)) die("sqlite open");
  SQ(db,"PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; PRAGMA cache_size=-400000; PRAGMA page_size=8192;");
  SQ(db,"CREATE TABLE meta(key TEXT PRIMARY KEY, val TEXT);"
    "CREATE TABLE functions(start INTEGER PRIMARY KEY, end INTEGER, unwind INTEGER, flags INTEGER, prolog INTEGER, frame INTEGER, handler INTEGER, parent INTEGER, kind INTEGER, ninsn INTEGER, stub INTEGER);"
    "CREATE TABLE calls(from_insn INTEGER, from_func INTEGER, \"to\" INTEGER, to_func INTEGER, kind INTEGER);"          // kind 0 call 1 jmp(tail)
    "CREATE TABLE refs(from_insn INTEGER, from_func INTEGER, target INTEGER, kind INTEGER, size INTEGER, w INTEGER);"   // kind 0 lea 1 mov 2 cmp 3 call 4 jmp 5 other
    "CREATE TABLE icalls(from_insn INTEGER, from_func INTEGER, disp INTEGER, base TEXT, idx TEXT, kind INTEGER);"        // kind 0 call 1 jmp
    "CREATE TABLE consts(from_insn INTEGER, from_func INTEGER, imm INTEGER, op TEXT, size INTEGER);"
    "CREATE TABLE strings(rva INTEGER PRIMARY KEY, enc INTEGER, nbytes INTEGER, text TEXT);"                              // enc 0 ascii 1 utf16
    "CREATE TABLE strrefs(string_rva INTEGER, from_insn INTEGER, from_func INTEGER);"
    "CREATE TABLE dptr(at INTEGER, target INTEGER, kind INTEGER);"                                                         // kind 0 func start, 1 string
    "CREATE TABLE vtables(rva INTEGER PRIMARY KEY, nslots INTEGER);"
    "CREATE TABLE vslots(vtable INTEGER, slot INTEGER, func INTEGER);"
    "CREATE TABLE mem(from_insn INTEGER, from_func INTEGER, disp INTEGER, base INTEGER, idx INTEGER, scale INTEGER, size INTEGER, kind INTEGER, frame INTEGER);" // frame 1 = rsp-based, or rbp-based in a function whose prologue makes rbp from rsp (a local/arg slot, not a member); base/idx 0..15 = rax..r15, NULL none; kind 0 read 1 write 2 lea 3 read+write
    "CREATE TABLE jtab(jmp_insn INTEGER, from_func INTEGER, tbl INTEGER, idx INTEGER, caseval INTEGER, target INTEGER, kind INTEGER, tbl2 INTEGER);"); // tbl = the table indexed by the case (the byte table for kind 2/3), tbl2 = the dword table behind it; kind 0 dword RVAs, 1 relative to the table, 2 byte index + dword RVAs
  SQ(db,"BEGIN");
  sqlite3_stmt *sC=prep(db,"INSERT INTO calls VALUES(?,?,?,?,?)"), *sR=prep(db,"INSERT INTO refs VALUES(?,?,?,?,?,?)"),
    *sI=prep(db,"INSERT INTO icalls VALUES(?,?,?,?,?,?)"), *sK=prep(db,"INSERT INTO consts VALUES(?,?,?,?,?)"),
    *sSR=prep(db,"INSERT INTO strrefs VALUES(?,?,?)"), *sF=prep(db,"INSERT INTO functions VALUES(?,?,?,?,?,?,?,?,?,?,?)"),
    *sM2=prep(db,"INSERT INTO mem VALUES(?,?,?,?,?,?,?,?,?)"), *sJ=prep(db,"INSERT INTO jtab VALUES(?,?,?,?,?,?,?,?)");
  size_t ncalls=0,nrefs=0,nic=0,nk=0,nsr=0,ninsn=0,nbad=0,nmem=0,njt=0,njsites=0,nstub=0,njreg=0;
  Hist hist[NH]; int nh=0; uint8_t*rbpfl=calloc(nF?nF:1,1);
  static const char*constops[]={"cmp","mov","movabs","test","and","or","xor","add","sub","imul","push",0};
  for(size_t fi=0;fi<nF;fi++){ Func*f=&F[fi]; uint32_t root=f->parent; size_t fin=0;
    uint32_t a=f->start; nh=0; long ri=findF(root); uint8_t*rbpf=&rbpfl[ri>=0?ri:fi]; int rbpframe=*rbpf||(ri>=0&&F[ri].frame==5); // unwind info names rbp as the frame register, or the prologue made it
    while(a<f->end){ const uint8_t*p=img+a; size_t n=f->end-a; uint64_t ad=imagebase+a;
      if(!cs_disasm_iter(cs,&p,&n,&ad,ins)){ a++; nbad++; continue; }
      fin++; cs_x86*x=&ins->detail->x86; uint32_t iaddr=a; a+=ins->size;
      const char*m=ins->mnemonic;
      int isc=(ins->id==X86_INS_CALL), isj=(ins->id==X86_INS_JMP);
      if(x->op_count==2&&x->operands[0].type==X86_OP_REG&&canon(cs,x->operands[0].reg)==5){   // rbp becomes a frame pointer: mov rbp,rsp / lea rbp,[rsp+X]
        if(ins->id==X86_INS_MOV&&x->operands[1].type==X86_OP_REG&&canon(cs,x->operands[1].reg)==4) rbpframe=1;
        else if(ins->id==X86_INS_LEA&&x->operands[1].type==X86_OP_MEM&&canon(cs,x->operands[1].mem.base)==4) rbpframe=1; }
      if((isc||isj)&&x->op_count==1&&x->operands[0].type==X86_OP_IMM){ uint64_t t=x->operands[0].imm; if(t>=imagebase&&t<imagebase+imgsize){ uint32_t to=(uint32_t)(t-imagebase); long tf=findF(to); uint32_t tfs=tf>=0?F[tf].parent:0;
          if(isc||tfs!=root){ sqlite3_bind_int(sC,1,iaddr);sqlite3_bind_int(sC,2,root);sqlite3_bind_int(sC,3,to);if(tf>=0)sqlite3_bind_int(sC,4,tfs);else sqlite3_bind_null(sC,4);sqlite3_bind_int(sC,5,isj);stepreset(sC);ncalls++; } } }
      if(isj&&x->op_count==1&&x->operands[0].type==X86_OP_REG){ njreg++; int e=jtab_try(cs,hist,nh,iaddr,root,canon(cs,x->operands[0].reg),sJ); if(e){njt+=e;njsites++;} else if(getenv("CODEDB_DEBUG")) fprintf(stderr,"nojt %x\n",iaddr); }
      { Hist*hh=&hist[nh<NH?nh:NH-1]; if(nh==NH){ memmove(hist,hist+1,(NH-1)*sizeof(Hist)); } else nh++;
        hh->addr=iaddr; hh->id=ins->id; hh->size=ins->size; hh->nops=x->op_count>3?3:x->op_count; for(int q=0;q<hh->nops;q++) hh->op[q]=x->operands[q]; }
      int kind=5; if(!strcmp(m,"lea"))kind=0; else if(!strncmp(m,"mov",3))kind=1; else if(!strncmp(m,"cmp",3)||!strcmp(m,"test")||!strncmp(m,"ucomis",6)||!strncmp(m,"comis",5))kind=2; else if(isc)kind=3; else if(isj)kind=4;
      for(int o=0;o<x->op_count;o++){ cs_x86_op*op=&x->operands[o];
        if(op->type==X86_OP_MEM&&op->mem.base!=X86_REG_RIP&&!isc&&!isj&&op->mem.disp!=0&&!op->mem.segment&&ins->id!=X86_INS_NOP&&(op->mem.base||op->mem.index)){
          int bc=canon(cs,op->mem.base), ic=canon(cs,op->mem.index);
          if(want_frame||bc!=4){ int acc=(op->access&CS_AC_READ?1:0)|(op->access&CS_AC_WRITE?2:0); if(o==0&&store_form(m,x->op_count)) acc=2; int mk=ins->id==X86_INS_LEA?2:acc==2?1:acc==3?3:0;
            int isframe=bc==4||(bc==5&&rbpframe);
            sqlite3_bind_int(sM2,1,iaddr);sqlite3_bind_int(sM2,2,root);sqlite3_bind_int64(sM2,3,op->mem.disp);
            if(bc>=0)sqlite3_bind_int(sM2,4,bc);else sqlite3_bind_null(sM2,4);
            if(ic>=0)sqlite3_bind_int(sM2,5,ic);else sqlite3_bind_null(sM2,5);
            sqlite3_bind_int(sM2,6,ic>=0?op->mem.scale:0);sqlite3_bind_int(sM2,7,op->size);sqlite3_bind_int(sM2,8,mk);sqlite3_bind_int(sM2,9,isframe);stepreset(sM2);nmem++; } }
        if(op->type==X86_OP_MEM){
          if(op->mem.base==X86_REG_RIP){ int64_t t=(int64_t)(imagebase+iaddr+ins->size)+op->mem.disp-(int64_t)imagebase; if(t>=0&&t<(int64_t)imgsize){
              sqlite3_bind_int(sR,1,iaddr);sqlite3_bind_int(sR,2,root);sqlite3_bind_int64(sR,3,t);sqlite3_bind_int(sR,4,kind);sqlite3_bind_int(sR,5,op->size);sqlite3_bind_int(sR,6,((op->access&CS_AC_WRITE)||(o==0&&store_form(m,x->op_count)))?1:0);stepreset(sR);nrefs++;
              long si=findS((uint32_t)t); if(si>=0){ sqlite3_bind_int64(sSR,1,S[si].rva);sqlite3_bind_int(sSR,2,iaddr);sqlite3_bind_int(sSR,3,root);stepreset(sSR);nsr++; } } }
          else if((isc||isj)&&o==0){ sqlite3_bind_int(sI,1,iaddr);sqlite3_bind_int(sI,2,root);sqlite3_bind_int64(sI,3,op->mem.disp);
            if(op->mem.base)sqlite3_bind_text(sI,4,cs_reg_name(cs,op->mem.base),-1,SQLITE_STATIC);else sqlite3_bind_null(sI,4);
            if(op->mem.index)sqlite3_bind_text(sI,5,cs_reg_name(cs,op->mem.index),-1,SQLITE_STATIC);else sqlite3_bind_null(sI,5);
            sqlite3_bind_int(sI,6,isj);stepreset(sI);nic++; } }
        else if(op->type==X86_OP_IMM && !isc && !isj){ int ok=0; for(int c=0;constops[c];c++) if(!strcmp(m,constops[c])){ok=1;break;}
          int64_t v=op->imm; if(ok&&(v>=0x10000||v<=-0x10000)){ uint64_t u=(uint64_t)v; int sz=op->size; if(sz==4)u&=0xffffffffu; else if(sz==2)u&=0xffff;
            sqlite3_bind_int(sK,1,iaddr);sqlite3_bind_int(sK,2,root);sqlite3_bind_int64(sK,3,(int64_t)u);sqlite3_bind_text(sK,4,m,-1,SQLITE_STATIC);sqlite3_bind_int(sK,5,sz);stepreset(sK);nk++; } } } }
    *rbpf=(uint8_t)rbpframe; ninsn+=fin;
    sqlite3_bind_int(sF,1,f->start);sqlite3_bind_int(sF,2,f->end);sqlite3_bind_int(sF,3,f->unwind);sqlite3_bind_int(sF,4,f->flags);sqlite3_bind_int(sF,5,f->prolog);sqlite3_bind_int(sF,6,f->frame);sqlite3_bind_int(sF,7,f->handler);sqlite3_bind_int(sF,8,f->parent);sqlite3_bind_int(sF,9,f->kind);sqlite3_bind_int(sF,10,(int)fin);
    { int sk=(f->parent==f->start&&f->end-f->start<=8)?stub_kind(img+f->start,f->end-f->start):0; if(sk) nstub++; sqlite3_bind_int(sF,11,sk); }
    stepreset(sF);
    if(fi%20000==0) fprintf(stderr,"  disassembled %zu/%zu functions, %zu insns (%.1fs)\n",fi,nF,ninsn,(double)(clock()-t0)/CLOCKS_PER_SEC); }
  // strings
  sqlite3_stmt*sS=prep(db,"INSERT INTO strings VALUES(?,?,?,?)"); char buf[4200];
  for(size_t i=0;i<nS;i++){ uint32_t len=S[i].enc?S[i].nbytes/2:S[i].nbytes; if(len>4096)len=4096; for(uint32_t k=0;k<len;k++) buf[k]=S[i].enc?img[S[i].rva+2*k]:img[S[i].rva+k]; buf[len]=0;
    sqlite3_bind_int(sS,1,S[i].rva);sqlite3_bind_int(sS,2,S[i].enc);sqlite3_bind_int(sS,3,S[i].nbytes);sqlite3_bind_text(sS,4,buf,len,SQLITE_TRANSIENT);stepreset(sS); }
  // data pointers, vtables
  sqlite3_stmt*sD=prep(db,"INSERT INTO dptr VALUES(?,?,?)"),*sV=prep(db,"INSERT INTO vtables VALUES(?,?)"),*sVS=prep(db,"INSERT INTO vslots VALUES(?,?,?)");
  size_t ndp=0,nvt=0,nvs=0;
  for(int s=0;s<nsec;s++){ if(sec[s].code||!sec[s].vs) continue; uint32_t b=(sec[s].va+7)&~7u,e=sec[s].va+sec[s].vs; if(e>imgsize)e=imgsize;
    uint32_t runstart=0; int runlen=0;
    for(uint32_t i=b;i+8<=e;i+=8){ uint64_t v=*(uint64_t*)(img+i); int isf=0;
      if(v>=imagebase+text_va&&v<imagebase+text_end){ uint32_t t=(uint32_t)(v-imagebase); if(findFstart(t)>=0){ isf=1; sqlite3_bind_int(sD,1,i);sqlite3_bind_int(sD,2,t);sqlite3_bind_int(sD,3,0);stepreset(sD);ndp++; } }
      else if(v>imagebase&&v<imagebase+imgsize){ uint32_t t=(uint32_t)(v-imagebase); if(in_data(t)&&findS(t)>=0){ sqlite3_bind_int(sD,1,i);sqlite3_bind_int(sD,2,t);sqlite3_bind_int(sD,3,1);stepreset(sD);ndp++; } }
      if(isf){ if(!runlen)runstart=i; runlen++; }
      if(!isf||i+16>e){ if(runlen>=2){ sqlite3_bind_int(sV,1,runstart);sqlite3_bind_int(sV,2,runlen);stepreset(sV);nvt++;
            for(int k=0;k<runlen;k++){ sqlite3_bind_int(sVS,1,runstart);sqlite3_bind_int(sVS,2,k);sqlite3_bind_int(sVS,3,(uint32_t)(*(uint64_t*)(img+runstart+8*k)-imagebase));stepreset(sVS);nvs++; } }
        runlen=0; } } }
  char kv[256]; sqlite3_stmt*sM=prep(db,"INSERT INTO meta VALUES(?,?)");
#define META(k,...) do{snprintf(kv,sizeof kv,__VA_ARGS__);sqlite3_bind_text(sM,1,k,-1,SQLITE_STATIC);sqlite3_bind_text(sM,2,kv,-1,SQLITE_TRANSIENT);stepreset(sM);}while(0)
  META("image_size","%ld",fsz); META("image_fnv","%016llx",(unsigned long long)fnv); META("imagebase","%llx",(unsigned long long)imagebase);
  META("text_start","%x",text_va); META("text_end","%x",text_end); META("instructions","%zu",ninsn); META("bad_bytes","%zu",nbad); META("mem_frame","%d",want_frame);
  META("built","%ld",(long)time(0)); META("functions","%zu",nF); META("pdata_functions","%zu",npdata);
  SQ(db,"COMMIT");
  fprintf(stderr,"indexing... (%.1fs)\n",(double)(clock()-t0)/CLOCKS_PER_SEC);
  SQ(db,"CREATE INDEX calls_to ON calls(\"to\"); CREATE INDEX calls_tofunc ON calls(to_func); CREATE INDEX calls_ff ON calls(from_func);"
    "CREATE INDEX refs_t ON refs(target); CREATE INDEX refs_ff ON refs(from_func);"
    "CREATE INDEX ic_disp ON icalls(disp); CREATE INDEX ic_ff ON icalls(from_func);"
    "CREATE INDEX k_imm ON consts(imm); CREATE INDEX k_ff ON consts(from_func);"
    "CREATE INDEX sr_s ON strrefs(string_rva); CREATE INDEX sr_ff ON strrefs(from_func);"
    "CREATE INDEX dp_t ON dptr(target); CREATE INDEX dp_at ON dptr(at);"
    "CREATE INDEX vs_f ON vslots(func); CREATE INDEX vs_v ON vslots(vtable,slot);"
    "CREATE INDEX f_parent ON functions(parent);"
    "CREATE INDEX mem_disp ON mem(disp); CREATE INDEX mem_ff ON mem(from_func);"
    "CREATE INDEX jt_j ON jtab(jmp_insn); CREATE INDEX jt_ff ON jtab(from_func); CREATE INDEX jt_t ON jtab(tbl);");
  SQ(db,"ANALYZE");
  sqlite3_close(db);
  if(rename(tmp,argv[2])) die("rename");
  fprintf(stderr,"done: %zu insns (bad bytes %zu), %zu calls, %zu refs, %zu icalls, %zu consts, %zu strings, %zu strrefs, %zu dptr, %zu vtables (%zu slots), %zu mem operands, %zu jump-table entries in %zu sites (of %zu jmp reg), %zu stubs in %.1fs\n",
    ninsn,nbad,ncalls,nrefs,nic,nk,nS,nsr,ndp,nvt,nvs,nmem,njt,njsites,njreg,nstub,(double)(clock()-t0)/CLOCKS_PER_SEC);
  return 0; }
