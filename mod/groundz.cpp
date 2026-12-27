#include "codepins.h"
#include "image.h"
#include "groundz.h"
#include "gamelayout.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
Ground groundAt(const Cast& cast,double x,double y,std::optional<double> hint,double over){
    Ground g;
    const bool given=hint&&std::isfinite(*hint);
    if(given)g.z=*hint;
    if(!cast||!std::isfinite(x)||!std::isfinite(y)||std::fabs(x)>Limit||std::fabs(y)>Limit){g.source=given?"given (no ground query)":"none (no ground query)";return g;}
    const double top=given?*hint+over:SkyZ,bottom=given?*hint-DownM:FloorZ;
    const auto hits=cast({x,y,top},{x,y,bottom});
    if(!hits){g.source=given?"given (the ground query did not run)":"none (the ground query did not run)";return g;}
    g.hits=hits->size();
    if(const auto z=highest(*hits,top)){g.z=*z;g.found=true;g.source="ground ("+std::to_string(hits->size())+" hit(s) of a ray from "+std::to_string(int(top))+" to "+std::to_string(int(bottom))+")";return g;}
    g.source=given?"given (no ground under the point: not streamed in?)":"none (no ground under the point: not streamed in?)";
    return g;
}
Ground floorAt(const Cast& cast,double x,double y,double z){
    const auto top=groundAt(cast,x,y,z);
    if(!top.found||top.z-z<HeadM)return top;
    const auto low=groundAt(cast,x,y,z,StepM);
    if(!low.found||std::fabs(low.z-z)>2)return top;                                    // no floor at that height
    const auto up=cast({x,y,low.z+0.1},{x,y,top.z+0.5});if(!up)return top;
    std::optional<double> over;for(const auto& h:*up)if(std::isfinite(h[2])&&(!over||h[2]<*over))over=h[2];
#ifndef MUTANT_GROUNDZ_IN_ROCK
    if(!over||*over-low.z<HeadM||*over>top.z-0.1)return top;                           // solid all the way up: a rock, and its top is the ground
#endif
#ifndef MUTANT_GROUNDZ_ROOF
    return low;
#else
    return top;
#endif
}
namespace {
// Everything at one place, from LandUpM over z down.
std::optional<std::vector<Hit>> column(const RayCast& ray,uint32_t layer,double x,double y,double z){
    if(!ray||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||std::fabs(x)>Limit||std::fabs(y)>Limit)return std::nullopt;
    return ray({x,y,z+LandUpM},{x,y,z-DownM},layer);
}
std::optional<double> landOf(const std::vector<Hit>& hits){
    std::optional<double> best;
#ifndef MUTANT_GROUNDZ_LAND_ANY
    for(const auto& h:hits)if(h.layer==LandLayer&&std::isfinite(h.at[2])&&(!best||h.at[2]>*best))best=h.at[2];
#else
    for(const auto& h:hits)if(std::isfinite(h.at[2])&&(!best||h.at[2]>*best))best=h.at[2];
#endif
    return best;
}
}
std::optional<double> landAt(const RayCast& ray,uint32_t layer,double x,double y,double z){const auto hits=column(ray,layer,x,y,z);return hits?landOf(*hits):std::nullopt;}
std::optional<Reach> reachAt(const RayCast& ray,uint32_t layer,double x,double y,double z){
    const auto hits=column(ray,layer,x,y,z);if(!hits)return std::nullopt;
    double low=1e18,high=-1e18;for(const auto& h:*hits)if(std::isfinite(h.at[2])){low=std::min(low,h.at[2]);high=std::max(high,h.at[2]);}
    if(low>high)return std::nullopt;
    return Reach{landOf(*hits).value_or(low),high};}
bool freeOf(const RayCast& ray,uint32_t layer,const Vec3& from,const Vec3& to){
    const auto hits=ray?ray(from,to,layer):std::nullopt;if(hits)for(const auto& h:*hits)if(h.layer!=LandLayer&&h.layer!=NoLayer)return false;
    return true;}
Ground floorOn(const RayCast& ray,uint32_t layer,double x,double y,double z){
    const auto hits=column(ray,layer,x,y,z);if(!hits)return floorAt(placesOf(ray,layer),x,y,z);
#ifndef MUTANT_GROUNDZ_HILL
    if(const auto land=landOf(*hits);land&&*land>z)z=*land;
#endif
    // One look for all of it: a ray tells a face from both sides, so whatever else is asked there is answered from the same hits.
    return floorAt([&](const Vec3& a,const Vec3& b)->std::optional<std::vector<Vec3>>{
        const double low=std::min(a[2],b[2]),high=std::max(a[2],b[2]);std::vector<Vec3> v;for(const auto& h:*hits)if(h.at[2]>=low&&h.at[2]<=high)v.push_back(h.at);return v;},x,y,z);
}
std::vector<Vec3> layPlaces(const Cast& cast,const Vec3& at){
    if(!cast||!std::isfinite(at[2]))return {};
    constexpr int Side=int(LayReachM/LayGridM)+1,Wide=2*Side+1;   // one row more than is used: the room beside the outermost
    struct Cell {bool floor=false;double z=0;int part=-1;};
    std::vector<Cell> cells(size_t(Wide*Wide));
    const auto cell=[&](int i,int j)->Cell*{return std::abs(i)>Side||std::abs(j)>Side?nullptr:&cells[size_t((i+Side)*Wide+j+Side)];};
    const auto place=[&](int i,int j,double z){return Vec3{at[0]+i*LayGridM,at[1]+j*LayGridM,z};};
    for(int i=-Side;i<=Side;++i)for(int j=-Side;j<=Side;++j){
        const auto p=place(i,j,at[2]);const auto g=floorAt(cast,p[0],p[1],p[2]);auto& c=*cell(i,j);c.z=g.z;c.floor=g.found&&std::fabs(g.z-at[2])<=LayHeightM;}
    constexpr int Next[4][2]={{1,0},{0,1},{-1,0},{0,-1}};
    // The floor in parts that can be walked, and which of them has the most of the floor the place itself stands on.
    int parts=0,best=-1;size_t most=0;
    for(int i=-Side;i<=Side;++i)for(int j=-Side;j<=Side;++j){
        if(!cell(i,j)->floor||cell(i,j)->part>=0)continue;
        const int part=parts++;size_t level=0;std::vector<std::array<int,2>> todo{{i,j}};cell(i,j)->part=part;
        while(!todo.empty()){
            const auto [a,b]=todo.back();todo.pop_back();const auto& from=*cell(a,b);if(std::fabs(from.z-at[2])<=LayStepM)++level;
            for(auto& n:Next){
                auto* to=cell(a+n[0],b+n[1]);if(!to||!to->floor||to->part>=0)continue;
#ifndef MUTANT_GROUNDZ_LAY_STEP
                if(std::fabs(to->z-from.z)>LayStepM)continue;
#endif
#ifndef MUTANT_GROUNDZ_LAY_WALL
                if(const auto wall=cast(place(a,b,from.z+LayCaseM),place(a+n[0],b+n[1],to->z+LayCaseM));wall&&!wall->empty())continue;
#endif
                to->part=part;todo.push_back({a+n[0],b+n[1]});}}
#ifndef MUTANT_GROUNDZ_LAY_FIRST_PART
        if(level>most){most=level;best=part;}
#else
        if(best<0){most=level;best=part;}
#endif
    }
    if(best<0)return {};
    std::vector<Vec3> roomy,any;
    for(int i=-Side;i<=Side;++i)for(int j=-Side;j<=Side;++j){
        const auto& c=*cell(i,j);if(c.part!=best||std::hypot(i*LayGridM,j*LayGridM)>LayReachM)continue;
        bool room=true;for(auto& n:Next){const auto* o=cell(i+n[0],j+n[1]);room&=o&&o->part==best;}
        any.push_back(place(i,j,c.z));if(room)roomy.push_back(any.back());}
#ifndef MUTANT_GROUNDZ_LAY_NO_ROOM
    auto& out=roomy.empty()?any:roomy;
#else
    auto& out=any;
#endif
    std::stable_sort(out.begin(),out.end(),[&](const Vec3& a,const Vec3& b){return std::hypot(a[0]-at[0],a[1]-at[1])+1e-6<std::hypot(b[0]-at[0],b[1]-at[1]);});
    return out;
}
bool inHill(const RayCast& ray,uint32_t layer,const Vec3& at){const auto land=landAt(ray,layer,at[0],at[1],at[2]);return land&&*land>at[2]+StepM;}
Cast placesOf(const RayCast& ray,uint32_t layer){
    if(!ray)return nullptr;
    return [ray,layer](const Vec3& from,const Vec3& to)->std::optional<std::vector<Vec3>>{
        const auto hits=ray(from,to,layer);if(!hits)return std::nullopt;
        std::vector<Vec3> out;for(const auto& h:*hits)out.push_back(h.at);return out;};
}
std::optional<Hit> nearest(const std::vector<Hit>& hits,const Vec3& from){
    std::optional<Hit> best;double bestD=0;
    for(const auto& h:hits){
        if(!std::isfinite(h.at[0])||!std::isfinite(h.at[1])||!std::isfinite(h.at[2]))continue;
        const double d=std::sqrt((h.at[0]-from[0])*(h.at[0]-from[0])+(h.at[1]-from[1])*(h.at[1]-from[1])+(h.at[2]-from[2])*(h.at[2]-from[2]));
#ifndef MUTANT_RAY_FARTHEST
        if(!best||d<bestD){best=h;bestD=d;}
#else
        if(!best||d>bestD){best=h;bestD=d;}
#endif
    }
    return best;
}
std::optional<std::vector<Ray>> parseRay(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::string verb;in>>verb;if(verb!="ray"||stamp.empty())return std::nullopt;
    std::string rest;std::getline(in,rest);
    const auto end=rest.rfind(stamp);if(end==std::string::npos||rest.find_first_not_of(" \t",end+stamp.size())!=std::string::npos)return std::nullopt;
    rest=rest.substr(0,end);
    std::vector<Ray> out;std::stringstream rays(rest);std::string one;
    while(std::getline(rays,one,';')){
        std::istringstream r(one);std::vector<std::string> w;for(std::string t;r>>t;)w.push_back(t);
        if(w.empty())continue;
        if(w.size()<6||w.size()>7)return std::nullopt;
        Ray ray;double v[6];
        for(size_t i=0;i<6;++i){char* e=nullptr;const double d=std::strtod(w[i].c_str(),&e);if(!e||*e||!std::isfinite(d)||std::fabs(d)>Limit)return std::nullopt;v[i]=d;}
        ray.from={v[0],v[1],v[2]};ray.to={v[3],v[4],v[5]};
        if(w.size()==7){char* e=nullptr;const unsigned long l=std::strtoul(w[6].c_str(),&e,0);if(!e||*e||w[6][0]=='-'||l>LayerMask)return std::nullopt;ray.layer=uint32_t(l);}
        out.push_back(ray);
        if(out.size()>MaxRays)return std::nullopt;}
    if(out.empty())return std::nullopt;
    return out;
}
std::string rayRow(size_t i,const Ray& r,const std::optional<std::vector<Hit>>& hits){
    std::ostringstream o;o<<"RAY "<<i<<" ";
    if(!hits){o<<"failed the ground query did not run";return o.str();}
    o<<"layer "<<r.layer<<" hits "<<hits->size();
    const auto h=nearest(*hits,r.from);
    if(!h){o<<" clear";return o.str();}
    const double d=std::sqrt((h->at[0]-r.from[0])*(h->at[0]-r.from[0])+(h->at[1]-r.from[1])*(h->at[1]-r.from[1])+(h->at[2]-r.from[2])*(h->at[2]-r.from[2]));
    char b[160];std::snprintf(b,sizeof b," first %.2f %.2f %.2f dist %.2f",h->at[0],h->at[1],h->at[2],d);o<<b;
    o<<" hitlayer ";if(h->layer==NoLayer)o<<"?";else o<<h->layer;
    o<<" kind ";if(!h->kind)o<<"?";else{char k[24];std::snprintf(k,sizeof k,"0x%llx",(unsigned long long)h->kind);o<<k;}
    return o.str();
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
// The pinned code the native cast needs. The Xbox app's build (docs/design/xbox.md): the same query (it inlines the
// hits' constructor and keeps a bigger frame; its first argument is unused in both builds, the arguments and the 0x40-byte
// hits and 0x28-byte filter as above), the same free (another scratch register), the getter without its thunk.
namespace {
const codepins::Pin QueryPin{"physics query",QueryFn,{0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xb0},
    {{"xbox",{0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xd0}}}};
const codepins::Pin FreePin{"engine free",game::Engine::Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9},
    {{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9}}}};
// get_CollisionFilterInfo's body: mov eax,[rcx+0x58]; mov [rdx],eax
const codepins::Pin FilterInfoPin{"collision filter info",FilterInfo,{0x8b,0x41,0x58,0x89}};
}
std::string checkNative(const discovery::Sampler& s,bool& layersReadable){
    uint64_t slot=0;layersReadable=false;
#ifndef MUTANT_GROUNDZ_ANY_QUERY
    if(!codepins::differs(s,QueryPin).empty())return "the physics query 0x1c20ce0 differs";
#endif
    if(!codepins::differs(s,FreePin).empty())return "the free 0x19d5870 differs";
    if(!s.read(s.base+FilterVtable,&slot,8)||slot!=s.base+FilterDtor)return "the query filter's vtable differs";
    // The MULE ground projection calls the query as read (0x2dd5ab5) with this filter's vtable (0x2dd550e).
    if(!codepins::direct(s,"ground projection call",ProjectionCall,0xe8,QueryFn).empty())return "the ground projection does not call the query";
    layersReadable=codepins::differs(s,FilterInfoPin).empty();
    return {};
}
#ifdef _WIN32
RayCast nativeRay(discovery::Sampler& s){
    bool layersReadable=false;
    if(auto why=checkNative(s,layersReadable);!why.empty())throw std::runtime_error(why);
    const mod::ImageBase base=s.base;const discovery::Sampler* sp=&s;
    return [base,sp,layersReadable](const Vec3& from,const Vec3& to,uint32_t layer)->std::optional<std::vector<Hit>>{
        for(double v:from)if(!std::isfinite(v))return std::nullopt;
        for(double v:to)if(!std::isfinite(v))return std::nullopt;
        if(layer>LayerMask)return std::nullopt;
        uint64_t world=0;std::memcpy(&world,reinterpret_cast<const void*>(base+WorldSlot),8);
        alignas(16) double ray[6]={from[0],from[1],from[2],to[0],to[1],to[2]};
        alignas(16) static uint8_t hits[MaxHits*HitSize];std::memset(hits,0,sizeof hits);
        alignas(16) uint8_t filter[FilterSize]{};
        const uint64_t vt=base+FilterVtable;std::memcpy(filter,&vt,8);
        const uint32_t mask=0xff;std::memcpy(filter+0x08,&layer,4);std::memcpy(filter+0x0c,&mask,4);
        using Query=int(*)(uint64_t,const double*,uint8_t*,uint32_t,uint8_t*,bool);
        const int n=reinterpret_cast<Query>(base+QueryFn)(world,ray,hits,MaxHits,filter,true);
        uint64_t data=0;std::memcpy(&data,filter+0x20,8);
        if(data)reinterpret_cast<void(*)(uint64_t)>(base+game::Engine::Free)(data);
        if(n<0||uint32_t(n)>MaxHits)return std::nullopt;
        std::vector<Hit> out;
        for(int i=0;i<n;++i){Hit h;std::memcpy(h.at.data(),hits+size_t(i)*HitSize+HitPlace,24);
            uint64_t inst=0;std::memcpy(&inst,hits+size_t(i)*HitSize+HitCollidable,8);
            uint64_t ivt=0;uint32_t info=0;h.body=inst;
            if(inst&&sp->readOnce(inst,&ivt,8)&&ivt>=base){const uint64_t rva=ivt-base;if(!image::unmapped(rva)&&rva<0x10000000)h.kind=rva;}
            if(inst&&layersReadable&&sp->readOnce(inst+InstanceFilterInfo,&info,4))h.layer=info&LayerMask;
            out.push_back(h);}
        return out;};
}
Cast native(discovery::Sampler& s){return placesOf(nativeRay(s),MuleLayer);}
#endif
}
