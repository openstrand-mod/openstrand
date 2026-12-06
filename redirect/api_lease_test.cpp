// The proxy's lease on the mod's API (api_lease.h): closed refuses, a held lease keeps close from draining, and readers
// that pause across close and reopen never run inside a closed window.
#include "api_lease.h"
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>
#define CHECK(x) do {if(!(x)){std::cerr<<"lease oracle: "<<__LINE__<<" "<<#x<<'\n';std::exit(1);}} while(0)
using namespace redirect::api;
int main(){
    Calls calls;
    {Lease closed(calls);CHECK(!closed);}
    calls.open();
    {Lease l(calls);CHECK(l);calls.close();CHECK(!calls.drained());Lease refused(calls);CHECK(!refused);}
    CHECK(calls.drained());calls.open();
    std::atomic<bool> done{false};std::atomic<unsigned> inside{0};
    std::vector<std::thread> readers;
    for(unsigned i=0;i<3;++i)readers.emplace_back([&]{while(!done){Lease l(calls);if(l){++inside;std::this_thread::yield();--inside;}}});
    for(unsigned n=0;n<2000;++n){calls.close();while(!calls.drained())std::this_thread::yield();CHECK(inside==0);calls.open();}
    done=true;for(auto& t:readers)t.join();calls.close();CHECK(calls.drained());
    std::cout<<"mod API leases passed\n";
}
