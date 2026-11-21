#include "swarm.h"
#include <cstdio>
#include <stdexcept>
#include <string>
int main(int argc,char** argv){
    try{
        world::swarm::Options o;
        for(int i=1;i<argc;++i){const std::string arg=argv[i];
            if(arg=="--measure"){o.budgets=false;continue;}
            if(i+1>=argc)throw std::runtime_error("expected --players N, --seconds N, --seed N or --measure");
            const std::string text=argv[++i];size_t end=0;const unsigned long n=std::stoul(text,&end);
            if(end!=text.size()||n>0xfffffffful)throw std::runtime_error("argument is not a uint32");
            if(arg=="--players")o.players=n;else if(arg=="--seconds")o.seconds=unsigned(n);else if(arg=="--seed")o.seed=uint32_t(n);
            else throw std::runtime_error("unknown option "+arg);
        }
        auto r=world::swarm::run(o);
        std::printf("swarm: players=%zu simulated_seconds=%u seed=%u handovers=%zu deliveries=%zu locker_takes=%zu presence=%llu pings=%llu likes=%llu\n",
            o.players,o.seconds,o.seed,r.handovers,r.deliveries,r.lockerTakes,(unsigned long long)r.published,(unsigned long long)r.pings,(unsigned long long)r.likes);
        std::printf("swarm: HTTP requests=%llu CPU_us/request=%.3f relay_datagrams=%llu CPU_us/datagram=%.3f tick_CPU_us=%.3f peak_KiB=%zu world_bytes=%zu budgets=%s\n",
            (unsigned long long)r.http.requests,r.http.microseconds(),(unsigned long long)r.datagrams.requests,r.datagrams.microseconds(),r.ticks.microseconds(),r.peakKiB,r.fileBytes,o.budgets?"enforced":"measurement only");
        for(auto& c:r.calls)std::printf("  %s requests=%llu CPU_us/request=%.3f\n",c.first.c_str(),(unsigned long long)c.second.requests,c.second.microseconds());
        std::puts("swarm: ownership, delivery, first-wins, caps and file round trip passed");return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"swarm oracle: %s\n",e.what());return 1;}
}
