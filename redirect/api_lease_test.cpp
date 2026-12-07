// The proxy's lease on the mod's API (api_lease.h): closed refuses, a held lease keeps close from draining, and readers
// that pause across close and reopen never run inside a closed window.
#include "api_lease.h"
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>
#define TEST_LABEL "lease"
#include "../common/test_support.h"
using namespace redirect::api;
int main(){
    Calls calls;
    {Lease closed(calls);REQUIRE_EXIT(!closed);}
    calls.open();
    {Lease l(calls);REQUIRE_EXIT(l);calls.close();REQUIRE_EXIT(!calls.drained());Lease refused(calls);REQUIRE_EXIT(!refused);}
    REQUIRE_EXIT(calls.drained());calls.open();
    std::atomic<bool> done{false};std::atomic<unsigned> inside{0};
    std::vector<std::thread> readers;
    for(unsigned i=0;i<3;++i)readers.emplace_back([&]{while(!done){Lease l(calls);if(l){++inside;std::this_thread::yield();--inside;}}});
    for(unsigned n=0;n<2000;++n){calls.close();while(!calls.drained())std::this_thread::yield();REQUIRE_EXIT(inside==0);calls.open();}
    done=true;for(auto& t:readers)t.join();calls.close();REQUIRE_EXIT(calls.drained());
    std::cout<<"mod API leases passed\n";
}
