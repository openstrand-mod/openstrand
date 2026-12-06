// A fault-tolerant copy (safecopy.h). Included once per module: by discovery.cpp on Windows (its reader is the one user;
// every program that has discovery.cpp gets the copy without another source to list), and by safecopy_test.cpp.
#include "safecopy.h"
#include <cstdint>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <csignal>
#include <cstring>
#include <ucontext.h>
#endif

// The copy: a leaf with no stack of its own (no unwind data needed), only volatile registers, so the handler can move a
// faulting thread to the `fault` label and it returns 0 from there as from any call. Arguments: Windows rcx, rdx, r8;
// System V rdi, rsi, rdx, moved to the same three first.
extern "C" {
bool mod_safecopy_run(void* out,const void* from,size_t n);
extern const char mod_safecopy_begin[],mod_safecopy_fault[];
}
#ifdef _WIN32
#define SAFECOPY_HIDDEN ""
#define SAFECOPY_ARGS ""
#else
#define SAFECOPY_HIDDEN ".hidden mod_safecopy_run\n.hidden mod_safecopy_begin\n.hidden mod_safecopy_fault\n"
#define SAFECOPY_ARGS "    mov %rdx,%r8\n    mov %rsi,%rdx\n    mov %rdi,%rcx\n"
#endif
asm(".text\n"
    ".p2align 4\n"
    ".globl mod_safecopy_run\n.globl mod_safecopy_begin\n.globl mod_safecopy_fault\n"
    SAFECOPY_HIDDEN
    "mod_safecopy_run:\n"
    SAFECOPY_ARGS
    "mod_safecopy_begin:\n"
    "1:  cmp $8,%r8\n"
    "    jb 2f\n"
    "    mov (%rdx),%rax\n"
    "    mov %rax,(%rcx)\n"
    "    add $8,%rdx\n"
    "    add $8,%rcx\n"
    "    sub $8,%r8\n"
    "    jmp 1b\n"
    "2:  test %r8,%r8\n"
    "    jz 3f\n"
    "    movzbl (%rdx),%eax\n"
    "    mov %al,(%rcx)\n"
    "    inc %rdx\n"
    "    inc %rcx\n"
    "    dec %r8\n"
    "    jmp 2b\n"
    "3:  mov $1,%eax\n"
    "    ret\n"
    "mod_safecopy_fault:\n"
    "    xor %eax,%eax\n"
    "    ret\n");

namespace mod::safecopy {
namespace {
bool inCopy(uint64_t ip){
    return ip>=reinterpret_cast<uint64_t>(mod_safecopy_begin)&&ip<reinterpret_cast<uint64_t>(mod_safecopy_fault);}
#ifdef _WIN32
LONG CALLBACK handler(EXCEPTION_POINTERS* e){
    if(!e||!e->ExceptionRecord||!e->ContextRecord)return EXCEPTION_CONTINUE_SEARCH;
    const auto code=e->ExceptionRecord->ExceptionCode;
    if(code!=EXCEPTION_ACCESS_VIOLATION&&code!=EXCEPTION_IN_PAGE_ERROR&&code!=EXCEPTION_GUARD_PAGE)return EXCEPTION_CONTINUE_SEARCH;
#ifdef MUTANT_SAFECOPY_UNHANDLED
    return EXCEPTION_CONTINUE_SEARCH;
#endif
    if(!inCopy(e->ContextRecord->Rip))return EXCEPTION_CONTINUE_SEARCH;
#ifndef MUTANT_SAFECOPY_GUARD_LOST
    // A guard page loses its guard on the hit; it belongs to the game (a stack's growth, a watch of its own): put it back.
    if(code==EXCEPTION_GUARD_PAGE&&e->ExceptionRecord->NumberParameters>=2){
        void* at=reinterpret_cast<void*>(e->ExceptionRecord->ExceptionInformation[1]);MEMORY_BASIC_INFORMATION m{};
        if(VirtualQuery(at,&m,sizeof m)&&m.State==MEM_COMMIT){DWORD old=0;VirtualProtect(at,1,m.Protect|PAGE_GUARD,&old);}}
#endif
    e->ContextRecord->Rip=reinterpret_cast<DWORD64>(mod_safecopy_fault);
    return EXCEPTION_CONTINUE_EXECUTION;
}
// Taken out when this module unloads (its static objects are destroyed then): a handler left behind would point into
// unmapped code.
struct Registration {
    PVOID handle=nullptr;
    Registration(){handle=AddVectoredExceptionHandler(1,handler);}
    ~Registration(){if(handle)RemoveVectoredExceptionHandler(handle);}
};
#else
void handler(int sig,siginfo_t*,void* raw){
    auto* uc=static_cast<ucontext_t*>(raw);
#ifndef MUTANT_SAFECOPY_UNHANDLED
    if(uc&&inCopy(uint64_t(uc->uc_mcontext.gregs[REG_RIP]))){uc->uc_mcontext.gregs[REG_RIP]=greg_t(reinterpret_cast<uint64_t>(mod_safecopy_fault));return;}
#endif
    signal(sig,SIG_DFL);raise(sig);
}
struct Registration {
    bool handle=false;
    Registration(){
        struct sigaction a;std::memset(&a,0,sizeof a);a.sa_sigaction=handler;a.sa_flags=SA_SIGINFO|SA_NODEFER;sigemptyset(&a.sa_mask);
        handle=sigaction(SIGSEGV,&a,nullptr)==0&&sigaction(SIGBUS,&a,nullptr)==0;}
};
#endif
}
bool install(){static Registration r;return bool(r.handle);}
bool copy(void* out,const void* from,size_t n){
    if(!n)return true;
    if(!out||!from)return false;
    return mod_safecopy_run(out,from,n);
}
}
