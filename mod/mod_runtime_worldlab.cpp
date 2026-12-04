// The shared world cargo lab readers on the game thread (worldlab.h; docs/design/world-cargo.md, "Live checks"): the game's
// memory goes in, log lines come out. Refused in a release build and without puppet_probe. The only write is the W4 tag.
#include "runtime.h"
#include <cstring>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::runWorldLab(const mod::worldlab::Command& c){
        namespace wl=mod::worldlab;
        bool release=false;
#ifdef COOP_RELEASE
        release=true;
#endif
        if(const char* why=wl::refusal(config.puppetProbe&&!cargoCommand.empty(),release);*why){note((std::string("WCARGO refused: ")+why+"\n").c_str());return;}
        if(!sampler){note("WCARGO refused: no game memory\n");return;}
        const wl::Log log=[this](const std::string& line){note(line.c_str());};
        uint64_t manager=0;if(cargoManagerSlot)sampler->read(cargoManagerSlot,&manager,8);
        switch(c.verb){
            case wl::Command::Verb::Census:{
                const auto anchor=anchorNow();std::optional<std::array<double,3>> porter;if(anchor.pose.available)porter=anchor.pose.position;
                wl::census(*sampler,manager,cargoManagerVtable,c,porter,log);break;}
            case wl::Command::Verb::Mule:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                const auto ms=mod::mulecargo::read(*sampler,mod::enemies::readMules(*sampler,sampler->base));
                wl::mules(*sampler,manager,cargoManagerVtable,c,porter,ms,log);break;}
            case wl::Command::Verb::Posts:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                wl::posts(*sampler,manager,cargoManagerVtable,c,porter,log);break;}
            case wl::Command::Verb::Gen:wl::generators(*sampler,manager,cargoManagerVtable,c,log);break;
            case wl::Command::Verb::Counter:wl::counter(*sampler,log);break;
            case wl::Command::Verb::Tag:
            case wl::Command::Verb::Untag:{
                // The game's own memory, after the record was read through the guarded sampler (the same write `field` does).
                const wl::Writer write=[](uint64_t address,const void* bytes,size_t n){
#ifdef _WIN32
                    std::memcpy(reinterpret_cast<void*>(address),bytes,n);return true;
#else
                    (void)address;(void)bytes;(void)n;return false;
#endif
                };
                worldTagger.tag(*sampler,manager,cargoManagerVtable,c,write,log);break;}
        }
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
