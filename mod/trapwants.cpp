// The boss options' policy (trapwants.h).
#include "trapwants.h"
#include "spawnwire.h"
namespace mod::trapwants {
Wants of(const std::map<uint32_t,spawnreg::Group>& groups){
    namespace sr=mod::spawnreg;Wants w;
    for(const auto& [k,g]:groups){
        w.weatherOff=w.weatherOff||(g.p.options.get("weather")=="off"&&g.state!=sr::State::Gone&&g.state!=sr::State::Refused);
#ifndef MUTANT_TRAPWANTS_ANY_STATE
        if(g.state!=sr::State::Alive)continue;
#endif
        if(g.p.options.get("mercy")=="true")w.mercy.push_back(k);
        if(g.p.kind=="quad"&&g.p.options.get("kind.reinforce")=="false")w.quiet.push_back(k);}
    return w;
}
std::string encode(const Wants& w){
    spawnreg::wire::Out o;o.u8(w.weatherOff);
    o.u32(uint32_t(w.mercy.size()));for(auto k:w.mercy)o.u32(k);
    o.u32(uint32_t(w.quiet.size()));for(auto k:w.quiet)o.u32(k);
    return o.take();
}
bool decode(const std::string& b,Wants& w){
    spawnreg::wire::In i(b);w=Wants{};w.weatherOff=i.u8()!=0;
    const uint32_t n=i.count(1u<<20);for(uint32_t k=0;k<n&&i.ok;++k)w.mercy.push_back(i.u32());
    const uint32_t m=i.count(1u<<20);for(uint32_t k=0;k<m&&i.ok;++k)w.quiet.push_back(i.u32());
    return i.done();
}
}
