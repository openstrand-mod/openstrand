#include "codepins.h"
#include "image.h"
#include "groundz.h"
#include "gamelayout.h"
#include <cstring>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::groundz {
std::optional<double> highest(const std::vector<Vec3>& hits,double top){
    std::optional<double> best;
    for(const auto& h:hits){
        if(!std::isfinite(h[2]))continue;
#ifndef MUTANT_GROUNDZ_ABOVE
        if(h[2]>top+0.01)continue;   // above the ray's start: not under the point
#endif
#ifndef MUTANT_GROUNDZ_LOWEST
        if(!best||h[2]>*best)best=h[2];
#else
        if(!best||h[2]<*best)best=h[2];
#endif
    }
    return best;
}
Ground groundAt(const Cast& cast,double x,double y,std::optional<double> hint){
    Ground g;
    const bool given=hint&&std::isfinite(*hint);
    if(given)g.z=*hint;
    if(!cast||!std::isfinite(x)||!std::isfinite(y)||std::fabs(x)>Limit||std::fabs(y)>Limit){g.source=given?"given (no ground query)":"none (no ground query)";return g;}
    const double top=given?*hint+TopM:SkyZ,bottom=given?*hint-DownM:FloorZ;
    const auto hits=cast({x,y,top},{x,y,bottom});
    if(!hits){g.source=given?"given (the ground query did not run)":"none (the ground query did not run)";return g;}
    g.hits=hits->size();
    if(const auto z=highest(*hits,top)){g.z=*z;g.found=true;g.source="ground ("+std::to_string(hits->size())+" hit(s) of a ray from "+std::to_string(int(top))+" to "+std::to_string(int(bottom))+")";return g;}
    g.source=given?"given (no ground under the point: not streamed in?)":"none (no ground under the point: not streamed in?)";
    return g;
}
std::optional<std::vector<std::array<double,3>>> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::string verb;in>>verb;if(verb!="groundz"||stamp.empty())return std::nullopt;
    std::string rest;std::getline(in,rest);
    const auto end=rest.rfind(stamp);if(end==std::string::npos||rest.find_first_not_of(" \t",end+stamp.size())!=std::string::npos)return std::nullopt;
    rest=rest.substr(0,end);
    std::vector<std::array<double,3>> out;std::stringstream points(rest);std::string one;
    while(std::getline(points,one,';')){
        std::istringstream p(one);std::vector<std::string> w;for(std::string t;p>>t;)w.push_back(t);
        if(w.empty())continue;
        if(w.size()<2||w.size()>3)return std::nullopt;
        std::array<double,3> v{0,0,NAN};
        for(size_t i=0;i<w.size();++i){char* e=nullptr;const double d=std::strtod(w[i].c_str(),&e);if(!e||*e||!std::isfinite(d)||std::fabs(d)>Limit)return std::nullopt;v[i]=d;}
        out.push_back(v);
        if(out.size()>256)return std::nullopt;}
    if(out.empty())return std::nullopt;
    return out;
}
#ifdef _WIN32
Cast native(discovery::Sampler& s){
    const uint8_t want[16]={0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xb0};
    const uint8_t wantFree[10]={0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9};
    uint8_t got[16]{};uint64_t slot=0;int32_t rel=0;uint8_t op=0;
    if(!mod::codepins::read(s,s.base+QueryFn,got,16)||std::memcmp(got,want,16))throw std::runtime_error("the physics query 0x1c20ce0 differs");
    if(!mod::codepins::read(s,s.base+game::Engine::Free,got,10)||std::memcmp(got,wantFree,10))throw std::runtime_error("the free 0x19d5870 differs");
    if(!s.read(s.base+FilterVtable,&slot,8)||slot!=s.base+0x1a47ea0)throw std::runtime_error("the query filter's vtable differs");
    // The MULE ground projection calls the query as read (0x2dd5ab5) with this filter's vtable (0x2dd550e).
    if(!s.read(s.base+0x2dd5ab5,&op,1)||op!=0xe8||!s.read(s.base+0x2dd5ab6,&rel,4)||0x2dd5ab5+5+int64_t(rel)!=int64_t(QueryFn))throw std::runtime_error("the ground projection does not call the query");
    const mod::ImageBase base=s.base;
    return [base](const Vec3& from,const Vec3& to)->std::optional<std::vector<Vec3>>{
        for(double v:from)if(!std::isfinite(v))return std::nullopt;
        for(double v:to)if(!std::isfinite(v))return std::nullopt;
        uint64_t world=0;std::memcpy(&world,reinterpret_cast<const void*>(base+WorldSlot),8);
        alignas(16) double ray[6]={from[0],from[1],from[2],to[0],to[1],to[2]};
        alignas(16) static uint8_t hits[MaxHits*HitSize];std::memset(hits,0,sizeof hits);
        alignas(16) uint8_t filter[FilterSize]{};
        const uint64_t vt=base+FilterVtable;std::memcpy(filter,&vt,8);
        const uint32_t layer=MuleLayer,mask=0xff;std::memcpy(filter+0x08,&layer,4);std::memcpy(filter+0x0c,&mask,4);
        using Query=int(*)(uint64_t,const double*,uint8_t*,uint32_t,uint8_t*,bool);
        const int n=reinterpret_cast<Query>(base+QueryFn)(world,ray,hits,MaxHits,filter,true);
        uint64_t data=0;std::memcpy(&data,filter+0x20,8);
        if(data)reinterpret_cast<void(*)(uint64_t)>(base+game::Engine::Free)(data);
        if(n<0||uint32_t(n)>MaxHits)return std::nullopt;
        std::vector<Vec3> out;
        for(int i=0;i<n;++i){Vec3 p{};std::memcpy(p.data(),hits+size_t(i)*HitSize+HitPlace,24);out.push_back(p);}
        return out;};
}
#endif
}
