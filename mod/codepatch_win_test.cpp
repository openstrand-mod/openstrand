// codepatch.cpp's Windows backend on this process's own pages (no game): a code page and a read-only table written and
// put back with their protection as it was, a function patched to jump to a thunk in the arena near the image and put
// back, data pages. Built with MinGW, run through Windows interop (Makefile codepatch-test).
#include "codepatch.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
using namespace mod::codepatch;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"codepatch windows oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
DWORD protectionOf(const void* p){MEMORY_BASIC_INFORMATION i{};VirtualQuery(p,&i,sizeof i);return i.Protect;}
uint8_t* page(DWORD protect,const uint8_t* fill,size_t n){
    auto* p=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(fill)std::memcpy(p,fill,n);
    DWORD old=0;VirtualProtect(p,4096,protect,&old);FlushInstructionCache(GetCurrentProcess(),p,4096);return p;}
}
int main(){
    // A function `mov eax,1; ret` on an execute-read page, patched to jump to a thunk `mov eax,2; ret` in the arena.
    const uint8_t one[16]={0xb8,1,0,0,0,0xc3,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc};
    uint8_t* fn=page(PAGE_EXECUTE_READ,one,sizeof one);
    using Fn=int(*)();CHECK(reinterpret_cast<Fn>(fn)()==1);
    const uint8_t two[6]={0xb8,2,0,0,0,0xc3};uint8_t* thunk=arena().put(two,sizeof two);
    CHECK(thunk!=nullptr);
    CHECK(thunk&&(protectionOf(thunk)&PAGE_EXECUTE_READWRITE));
    const auto* image=reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    CHECK(thunk>image&&uint64_t(thunk-image)<0x80000000ull);   // near the image: a rel32 from its code reaches it
    Group g("test");std::string why;
    const uint64_t at=reinterpret_cast<uint64_t>(fn);
    CHECK(g.apply({code("entry",at,jump(Jump::Ind14,at,reinterpret_cast<uint64_t>(thunk)),std::vector<uint8_t>(one,one+14))},why));
    CHECK(reinterpret_cast<Fn>(fn)()==2);
    CHECK(protectionOf(fn)==PAGE_EXECUTE_READ);                // the code page's protection back as it was
    CHECK(g.restore(why));CHECK(reinterpret_cast<Fn>(fn)()==1);CHECK(!g.live());
    // A read-only table (a vtable): a slot swapped with one atomic store, the page read-only again, then put back.
    uint64_t vt[4]={11,22,33,44};uint8_t* table=page(PAGE_READONLY,reinterpret_cast<const uint8_t*>(vt),sizeof vt);
    const uint64_t slotAt=reinterpret_cast<uint64_t>(table)+8;
    Group s("vtable");
    CHECK(!s.apply({slot("slot 1",slotAt,99,23)},why));       // not the expected function: refused
    CHECK(s.apply({slot("slot 1",slotAt,99,22)},why));
    uint64_t now=0;std::memcpy(&now,table+8,8);CHECK(now==99);
    CHECK(protectionOf(table)==PAGE_READONLY);
    CHECK(!(protectionOf(table)&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE)));   // never made executable
    // restoreAll() at shutdown puts back what is left.
    const auto r=restoreAll();CHECK(r.restored==1&&r.conflicts.empty());std::memcpy(&now,table+8,8);CHECK(now==22);CHECK(!s.live());
    // Writes to memory that is not there fail.
    CHECK(!process().write(0x1000,two,1));
    uint8_t* reserved=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE,PAGE_NOACCESS));
    CHECK(!process().write(reinterpret_cast<uint64_t>(reserved),two,1));
    // Data pages: zeroed and writable, not executable.
    uint8_t* data=dataPages(8192);CHECK(data&&data[0]==0&&data[8191]==0);
    if(data){data[100]=7;CHECK(protectionOf(data)==PAGE_READWRITE);releasePages(data);}
    CHECK(process().protectionsLeft()==0);
    if(failures){std::fprintf(stderr,"codepatch windows test: %d failures\n",failures);return 1;}
    std::puts("codepatch windows test: code page, read-only table, arena thunk near the image, restoreAll, data pages passed");
    return 0;
}
