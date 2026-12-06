// The fault-safe copy (safecopy.h) and the Sampler's reads without a game: a copy from memory that is unreadable, freed
// or a guard page returns false instead of crashing, a good one copies every byte; the Sampler's reads of records up to
// 512 bytes allocate nothing. On Windows (built with the mod's compiler, run through WSL interop when there is one) also
// the host reader: memory freed after its region was checked (inside the region cache's time) fails the read.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "safecopy.h"     // discovery.cpp brings the copy on Windows
#else
#include "safecopy.inc"
#endif
#include "discovery.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>
#ifndef _WIN32
#include <sys/mman.h>
#include <unistd.h>
#endif
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"safecopy: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)

// Allocations, counted while `counting` is set (the Sampler's reads must make none).
static std::atomic<bool> counting{false};static std::atomic<unsigned> allocations{0};
void* operator new(size_t n){if(counting)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,size_t) noexcept{std::free(p);}

static size_t pageSize(){
#ifdef _WIN32
    SYSTEM_INFO i;GetSystemInfo(&i);return i.dwPageSize;
#else
    return size_t(sysconf(_SC_PAGESIZE));
#endif
}
static unsigned char* pages(size_t n){
#ifdef _WIN32
    return static_cast<unsigned char*>(VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
#else
    void* p=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);return p==MAP_FAILED?nullptr:static_cast<unsigned char*>(p);
#endif
}
static void noAccess(unsigned char* p,size_t n){
#ifdef _WIN32
    DWORD old;VirtualProtect(p,n,PAGE_NOACCESS,&old);
#else
    mprotect(p,n,PROT_NONE);
#endif
}
static void release(unsigned char* p,size_t n){
#ifdef _WIN32
    (void)n;VirtualFree(p,0,MEM_RELEASE);
#else
    munmap(p,n);
#endif
}

static void copies(){
    using mod::safecopy::copy;
    CHECK(mod::safecopy::install());CHECK(mod::safecopy::install());
    const size_t page=pageSize();
    auto* p=pages(3*page);CHECK(p);if(!p)return;
    for(size_t i=0;i<3*page;++i)p[i]=static_cast<unsigned char>(i*7+3);
    // Every length 0..100 and every alignment 0..15: the bytes, all of them.
    for(size_t at=0;at<16;++at)for(size_t n=0;n<=100;++n){unsigned char out[128];std::memset(out,0xee,sizeof out);
        CHECK(copy(out,p+at,n));CHECK(std::memcmp(out,p+at,n)==0);CHECK(n==sizeof out||out[n]==0xee);}
    unsigned char out[64];
    CHECK(copy(out,p,0));CHECK(!copy(nullptr,p,8));CHECK(!copy(out,nullptr,8));
    // The third page made unreadable: wholly inside it, and across its start (a record that runs off the end).
    noAccess(p+2*page,page);
    for(int round=0;round<1000;++round){
        CHECK(!copy(out,p+2*page,16));
        CHECK(!copy(out,p+2*page-5,16));
        CHECK(!copy(out,p+2*page-8,64));
        CHECK(copy(out,p+2*page-16,16)&&std::memcmp(out,p+2*page-16,16)==0);}
    // Freed.
    release(p,3*page);
    CHECK(!copy(out,p,16));CHECK(!copy(out,p+page,1));
#ifdef _WIN32
    // A guard page: the read fails and the page keeps its guard (it is the game's).
    auto* g=pages(page);CHECK(g);
    if(g){DWORD old;VirtualProtect(g,page,PAGE_READWRITE|PAGE_GUARD,&old);
        CHECK(!copy(out,g,16));
        MEMORY_BASIC_INFORMATION m{};CHECK(VirtualQuery(g,&m,sizeof m)&&(m.Protect&PAGE_GUARD));
        VirtualFree(g,0,MEM_RELEASE);}
#endif
}

static void sampler(){
    std::vector<unsigned char> memory(4096);for(size_t i=0;i<memory.size();++i)memory[i]=static_cast<unsigned char>(i);
    const uint64_t base=0x140000000;
    mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){if(a<base||a+n>base+memory.size())return false;std::memcpy(out,memory.data()+(a-base),n);return true;},base);
    unsigned char out[600];
    counting=true;
    bool ok=s.read(base+3,out,16)&&s.read(base+16,out,48)&&s.read(base+1,out,512)&&s.readStrict(base+8,out,8)&&s.readStrict(base+5,out,300);
    counting=false;
    CHECK(ok);CHECK(std::memcmp(out,memory.data()+5,300)==0);
    CHECK(allocations==0);   // no heap per read up to 512 bytes
    CHECK(s.read(base,out,600)&&std::memcmp(out,memory.data(),600)==0);   // a larger read still works (on the heap)
}

#ifdef _WIN32
static void hostReader(){
    const size_t page=pageSize();
    auto* p=pages(page);CHECK(p);if(!p)return;
    for(size_t i=0;i<page;++i)p[i]=static_cast<unsigned char>(i);
    unsigned char out[32];
    CHECK(mod::discovery::hostRead(reinterpret_cast<uint64_t>(p)+4,out,32)&&std::memcmp(out,p+4,32)==0);   // its region is now cached
    VirtualFree(p,0,MEM_RELEASE);
    // Within the cache's 100 ms the region still looks readable: the copy itself must catch the fault.
    CHECK(!mod::discovery::hostRead(reinterpret_cast<uint64_t>(p)+4,out,32));
    CHECK(!mod::discovery::hostRead(reinterpret_cast<uint64_t>(p),out,8));
}
#endif

int main(){
    copies();
    sampler();
#ifdef _WIN32
    hostReader();
#endif
    if(failures){std::fprintf(stderr,"safecopy: %u failures\n",failures);return 1;}
    std::puts("safecopy test passed");return 0;
}
