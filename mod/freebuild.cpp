#include "freebuild.h"
#include "image.h"
#include <cstring>
#include <vector>
namespace mod::freebuild {
const char* label(State s){return s==State::On?"on":s==State::Off?"off":s==State::Differs?"differs":"failed";}
namespace {
// One rule as this build has it: where its first changed byte is and its bytes.
struct Site {uint64_t at;std::array<uint8_t,4> before;std::array<uint8_t,2> off,on;uint8_t n;std::array<uint8_t,5> after;};
std::vector<Site> sites(const mod::ImageBase& base){
    std::vector<Site> out;
    const bool xbox=base.map()&&std::strcmp(base.map()->name,"xbox")==0;
#ifdef MUTANT_FREEBUILD_PINNED_BYTES
    (void)xbox;const bool own=false;
#else
    const bool own=xbox;
#endif
    for(size_t k=0;k<Patches.size();++k){
        const auto& p=Patches[k];
        if(own){const auto& v=XboxPatches[k];out.push_back({base+p.rva,v.before,v.off,v.on,v.n,v.after});}
        else out.push_back({base+p.rva,p.before,{p.off,0},{p.on,0},1,p.after});
    }
    return out;
}
// A byte at `at` that is another rule's changed byte, in either position: accepted as that rule's.
bool same(const std::vector<Site>& all,uint64_t at,uint8_t want,uint8_t got){
    for(auto& q:all)if(at>=q.at&&at-q.at<q.n){const size_t i=size_t(at-q.at);return got==q.off[i]||got==q.on[i];}
    return got==want;
}
}
State apply(mod::ImageBase base,bool on,const Read& read,const Write& write){
    const auto all=sites(base);
    for(auto& p:all)if(image::unmapped(p.at))return State::Differs;
#ifndef MUTANT_FREEBUILD_NOCHECK
    for(auto& p:all){
        std::array<uint8_t,11> now{};const size_t len=4+p.n+5;
        if(!read(p.at-4,now.data(),len))return State::Differs;
        for(unsigned i=0;i<4;++i)if(!same(all,p.at-4+i,p.before[i],now[i]))return State::Differs;
        bool isOff=true,isOn=true;
        for(unsigned i=0;i<p.n;++i){isOff&=now[4+i]==p.off[i];isOn&=now[4+i]==p.on[i];}
        if(!isOff&&!isOn)return State::Differs;
        for(unsigned i=0;i<5;++i)if(!same(all,p.at+p.n+i,p.after[i],now[4+p.n+i]))return State::Differs;
    }
#endif
    std::vector<std::array<uint8_t,2>> was(all.size());
    for(size_t k=0;k<all.size();++k)if(!read(all[k].at,was[k].data(),all[k].n))return State::Differs;
    for(size_t k=0;k<all.size();++k){
        auto& p=all[k];const auto& value=on?p.on:p.off;
        for(unsigned i=0;i<p.n;++i){
            if(was[k][i]==value[i])continue;
            if(!write(p.at+i,value[i])){
#ifndef MUTANT_FREEBUILD_ROLLBACK
                for(unsigned j=0;j<i;++j)write(p.at+j,was[k][j]);
                for(size_t b=0;b<k;++b)for(unsigned j=0;j<all[b].n;++j)write(all[b].at+j,was[b][j]);
#endif
                return State::Failed;
            }
        }
    }
    return on?State::On:State::Off;
}
}
