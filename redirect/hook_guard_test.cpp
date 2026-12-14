// The hooks' re-entry guard (hook_guard.h): a hook whose work faults and whose fault handler calls the hook again
// (the tester crash: GetProcAddress hook, game handler, GetProcAddress hook, ...) must not recurse, a call while the
// process ends must not do the hook's work, and the depth must come back to zero when the hook is left by a throw.
#include "hook_guard.h"
#include <functional>
#include <iostream>
#include <stdexcept>
#include <thread>
#define TEST_LABEL "hook guard"
#include "../common/test_support.h"
using redirect::HookScope;
namespace {
constexpr unsigned Limit=40;   // the real stack ran out after ~846 rounds; anything past this is the runaway
unsigned calls=0,works=0;
std::function<void()> on_fault;
// A hook the way hook_GetProcAddress uses the guard: real result 1 when passed through, 2 when it did its work.
int hook(bool exiting=false) {
    if(++calls>Limit) {std::cout<<"hook guard: runaway recursion ("<<calls<<" calls)\n";std::exit(1);}
    HookScope scope(exiting);
    if(scope.nested()) return 1;
    ++works;
    if(on_fault) on_fault();   // the hook's work faults; the game's handler runs on top of it
    return 2;
}
}
int main() {
    // 1. Faulting hook, handler calls the hook again: exactly one round of work, the handler's call is passed through.
    int inner=0;
    on_fault=[&]{inner=hook();};
    REQUIRE_EXIT(hook()==2);
    REQUIRE_EXIT(inner==1);REQUIRE_EXIT(works==1);REQUIRE_EXIT(calls==2);REQUIRE_EXIT(redirect::hook_depth==0);
    // 2. The guard is released when the hook is left by a throw, so later calls do their work again.
    calls=works=0;on_fault=[]{throw std::runtime_error("fault");};
    try {hook();REQUIRE_EXIT(false);} catch(const std::runtime_error&) {}
    REQUIRE_EXIT(redirect::hook_depth==0);
    on_fault=nullptr;REQUIRE_EXIT(hook()==2);REQUIRE_EXIT(works==2);
    // 3. While the process ends the hook does none of its work.
    calls=works=0;REQUIRE_EXIT(hook(true)==1);REQUIRE_EXIT(works==0);REQUIRE_EXIT(redirect::hook_depth==0);
    // 4. Separate threads do not see each other's depth.
    on_fault=nullptr;calls=works=0;
    {HookScope outer;int other=0;std::thread t([&]{other=hook();});t.join();REQUIRE_EXIT(other==2);}
    std::cout<<"hook guard passed\n";
}
