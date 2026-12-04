#include "worldgen.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
namespace mod::worldgen {
namespace {
constexpr uint64_t UserLimit=0x0000800000000000ULL;
template<class T> T at(const uint8_t* r,unsigned o){T v;std::memcpy(&v,r+o,sizeof v);return v;}
}
std::map<uint64_t,Origin> read(const discovery::Sampler& s,std::string* why){
    std::map<uint64_t,Origin> out;
    auto fail=[&](const char* text){if(why)*why=text;return out;};
    uint64_t mgr=0,slots=0;int32_t count=0;
    if(!s.read(s.base+GeneratorManagerRva,&mgr,8)||!mgr||mgr>=UserLimit)return fail("the generator manager is not readable");
    if(!s.read(mgr+0x50,&count,4)||count<0||unsigned(count)>MaxSlots)return fail("the generator slot count is not readable");
    if(!s.read(mgr+0x58,&slots,8)||(count&&(!slots||slots>=UserLimit||slots>UINT64_MAX-uint64_t(count)*0x20)))return fail("the generator slot table is not readable");
    std::vector<uint8_t> chunk(size_t(0x20)*64);
    for(int first=0;first<count;first+=64){
        const int n=std::min(64,count-first);const uint64_t from=slots+uint64_t(first)*0x20;
        if(!s.readOnce(from,chunk.data(),size_t(n)*0x20))continue;   // a page that cannot be read: those slots are not marked this time
        for(int k=0;k<n;++k){
            const uint8_t* one=chunk.data()+size_t(k)*0x20;
            uint64_t node=at<uint64_t>(one,0);
            if(!node)continue;
            Origin o;
#ifndef MUTANT_WORLDGEN_UID_FROM_INDEX
            o.uid=at<uint32_t>(one,0xc);
#else
            o.uid=uint32_t(first+k);
#endif
#ifndef MUTANT_WORLDGEN_SEED_DROPPED
            o.seed=at<uint32_t>(one,8);
#endif
            o.flags=at<uint16_t>(one,0x16);
            unsigned walked=0;
            while(node&&node<UserLimit&&walked<MaxNodes){
                uint8_t nb[0x40];if(!s.read(node,nb,0x40))break;
                const uint64_t handle=at<uint64_t>(nb,0x20);++walked;
                if(handle)out.emplace(handle,o);
#ifdef MUTANT_WORLDGEN_FIRST_NODE_ONLY
                break;
#endif
                node=at<uint64_t>(nb,0);}
        }
    }
    return out;
}
size_t annotate(std::vector<cargo::Record>& records,const std::map<uint64_t,Origin>& origins){
    size_t n=0;
    for(auto& r:records){
        if(r.mission)continue;
        auto it=origins.find(r.slot);if(it==origins.end())continue;
        r.generator=it->second.uid;r.round=it->second.seed;++n;}
    return n;
}

std::vector<std::string> Watch::update(const std::vector<cargo::Record>& records,const std::map<uint64_t,Origin>& origins,bool full){
    std::vector<std::string> out;
    auto say=[&](const std::string& text){if(lines_<MaxLines){out.push_back("WCARGO "+text);if(++lines_==MaxLines)out.push_back("WCARGO no more lines (cap reached)");}};
    auto hex=[](uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",(unsigned long long)v);return std::string(b);};
    std::set<uint64_t> present;
    for(auto& r:records){
        present.insert(r.slot);
        auto o=origins.find(r.slot);const bool linked=o!=origins.end()&&!r.mission;
        auto it=seen_.find(r.slot);
        if(it==seen_.end()){
            if(!linked)continue;
            seen_[r.slot]={o->second.uid,o->second.seed,r.index,cargo::location(r),true};
            auto l=last_.find(o->second.uid);
            std::string what="first";
            if(l!=last_.end())what=std::string("new (after handle ")+hex(l->second.handle)+(l->second.seed==o->second.seed?", the same seed: the same round again)":", seed "+std::to_string(l->second.seed)+" before: the next round)");
            say("generated record "+std::to_string(r.index)+" handle "+hex(r.slot)+" item "+std::to_string(r.hash)+" uid "+std::to_string(o->second.uid)+" seed "+std::to_string(o->second.seed)+" loc "+std::to_string(cargo::location(r))+" ["+what+"]");
            last_[o->second.uid]={r.slot,o->second.seed};
            continue;}
        Seen& s=it->second;
        if(cargo::location(r)!=s.loc){say("generated record "+std::to_string(r.index)+" handle "+hex(r.slot)+" uid "+std::to_string(s.uid)+" moved: loc "+std::to_string(s.loc)+" -> "+std::to_string(cargo::location(r))+" carrier "+std::to_string(r.carrier)+(linked?" (still linked)":" (not linked)"));s.loc=cargo::location(r);}
        if(linked&&!s.linked){say("generated record "+std::to_string(r.index)+" handle "+hex(r.slot)+" uid "+std::to_string(s.uid)+" linked again");s.linked=true;}
#ifndef MUTANT_WORLDGEN_UNLINK_SILENT
        if(!linked&&s.linked){say("generated record "+std::to_string(r.index)+" handle "+hex(r.slot)+" uid "+std::to_string(s.uid)+" unlinked: the generator let go of it, the record is still there (loc "+std::to_string(s.loc)+")");s.linked=false;}
#endif
        if(linked&&o->second.seed!=s.seed){say("generator "+std::to_string(s.uid)+" seed "+std::to_string(s.seed)+" -> "+std::to_string(o->second.seed)+" while its record "+hex(r.slot)+" exists");s.seed=o->second.seed;}
    }
#ifndef MUTANT_WORLDGEN_FREED_PARTIAL
    if(full)
#endif
    for(auto it=seen_.begin();it!=seen_.end();){
        if(present.count(it->first)){++it;continue;}
        say("generated record handle "+hex(it->first)+" uid "+std::to_string(it->second.uid)+" freed (last loc "+std::to_string(it->second.loc)+(it->second.linked?", still linked":", already unlinked")+")");
        it=seen_.erase(it);}
    return out;
}
}
