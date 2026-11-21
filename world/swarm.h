#pragma once
// Accelerated, game-free group workload against one World/Front and its broadcast Relay.
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
namespace world::swarm {
struct Options {
    size_t players=30;
    unsigned seconds=180;
    uint32_t seed=713;
    bool budgets=true;
};
struct Timing {
    uint64_t requests=0;
    double cpuSeconds=0;
    double microseconds() const {return requests?cpuSeconds*1000000/double(requests):0;}
};
struct Report {
    std::map<std::string,Timing> calls;
    Timing http,datagrams,ticks;
    size_t peakKiB=0,fileBytes=0,handovers=0,deliveries=0,lockerTakes=0;
    uint64_t published=0,pings=0,likes=0;
};
// Throws on an invariant failure. The test driver prints the failing oracle and exits 1.
Report run(const Options&);
}
