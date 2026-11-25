// Structures in a boss trap's tar (tarstructs.h).
#include "tarstructs.h"
#include "discovery.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::tarstructs {
namespace ms=mod::mstate;
bool spares(const std::string& kind,const trapopts::Options& o){
#ifndef MUTANT_TARSTRUCTS_ANY_KIND
    if(!trapopts::listed(Kinds,kind))return false;
#endif
#ifdef MUTANT_TARSTRUCTS_DEFAULT_SINK
    return o.has("tar.structures")&&o.get("tar.structures")=="spare";   // the mutant: a trap without the option sinks
#else
    return o.get("tar.structures")=="spare";
#endif
}
double radius(const trapopts::Options& o){
    const int e=o.number("tar.encounter",0);
    return std::max(SpareRadiusM,e>0?e+EncounterMarginM:0.0);
}
bool inside(const std::vector<Circle>& cs,double x,double y){
    for(const auto& c:cs){const double dx=x-c.x,dy=y-c.y;
#ifdef MUTANT_TARSTRUCTS_OUTSIDE
        (void)dx;(void)dy;return true;   // the mutant: every structure anywhere is spared
#else
        if(dx*dx+dy*dy<=c.r*c.r)return true;
#endif
    }
    return false;
}
std::vector<Circle> Tracker::step(const std::map<uint32_t,spawnreg::Group>& groups,uint64_t now){
    using S=spawnreg::State;
    for(const auto& [key,g]:groups){
        if(!spares(g.p.kind,g.p.options))continue;
        if(g.state==S::Placing||g.state==S::Alive||g.state==S::Releasing){
            auto& s=seen_[key];s.c={g.p.at[0],g.p.at[1],radius(g.p.options)};s.until=now+LingerMs;}}
    std::vector<Circle> out;
    for(auto it=seen_.begin();it!=seen_.end();){
        auto g=groups.find(it->first);
        const bool live=g!=groups.end()&&(g->second.state==S::Placing||g->second.state==S::Alive||g->second.state==S::Releasing);
#ifdef MUTANT_TARSTRUCTS_NO_LINGER
        if(!live){it=seen_.erase(it);continue;}   // the mutant: dropped the moment its trap is gone
#endif
        if(!live&&now>=it->second.until){it=seen_.erase(it);continue;}
        if(out.size()<MaxCircles)out.push_back(it->second.c);
        ++it;}
    return out;
}

// ---- The hook's table: a seqlock ----
namespace {
struct Slot {std::atomic<double> x{0},y{0},r{0};};
Slot slots[MaxCircles];std::atomic<uint32_t> slotCount{0},seq{0};std::atomic<uint64_t> sparedN{0};std::atomic<bool> hooked{false};
TarFn tarOriginal=nullptr;
}
void publish(const std::vector<Circle>& cs){
    const uint32_t s=seq.load(std::memory_order_relaxed);
    seq.store(s+1,std::memory_order_relaxed);std::atomic_thread_fence(std::memory_order_release);
    const size_t n=std::min(cs.size(),MaxCircles);
    for(size_t i=0;i<n;++i){slots[i].x.store(cs[i].x,std::memory_order_relaxed);slots[i].y.store(cs[i].y,std::memory_order_relaxed);slots[i].r.store(cs[i].r,std::memory_order_relaxed);}
    slotCount.store(uint32_t(n),std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);seq.store(s+2,std::memory_order_release);
}
namespace {
bool snapshot(std::vector<Circle>* out,double x,double y,bool& in){
    for(int tries=0;tries<256;++tries){
        const uint32_t a=seq.load(std::memory_order_acquire);if(a&1)continue;
        const uint32_t n=std::min<uint32_t>(slotCount.load(std::memory_order_relaxed),uint32_t(MaxCircles));bool hit=false;
        if(out)out->clear();
        for(uint32_t i=0;i<n;++i){Circle c{slots[i].x.load(std::memory_order_relaxed),slots[i].y.load(std::memory_order_relaxed),slots[i].r.load(std::memory_order_relaxed)};
            if(out)out->push_back(c);else if(!hit)hit=inside({c},x,y);}
        std::atomic_thread_fence(std::memory_order_acquire);
        if(seq.load(std::memory_order_relaxed)==a){in=hit;return true;}}
    return false;
}
}
std::vector<Circle> published(){std::vector<Circle> v;bool in=false;snapshot(&v,0,0,in);return v;}
bool spared(double x,double y){bool in=false;return snapshot(nullptr,x,y,in)&&in;}
uint64_t sparedCount(){return sparedN.load(std::memory_order_relaxed);}
void useTarValue(TarFn f){tarOriginal=f;}
bool installed(){return hooked.load(std::memory_order_acquire);}
float hook(const double* p,uint64_t entity){
    const float v=tarOriginal?tarOriginal(p,entity):0.f;
    if(v>0&&p&&slotCount.load(std::memory_order_relaxed)&&spared(p[0],p[1])){sparedN.fetch_add(1,std::memory_order_relaxed);
#ifndef MUTANT_TARSTRUCTS_SINK_SPARED
        return 0.f;
#endif
    }
    return v;
}
#ifdef _WIN32
namespace {
void writeCode(uint64_t at,const void* bytes,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("structure tick code cannot be written");
    std::memcpy(reinterpret_cast<void*>(at),bytes,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
}
void install(discovery::Sampler& s){
    if(installed())return;
    uint8_t got[SiteBytes.size()]{},head[TarValueHead.size()]{},pad[12]{};
    if(!s.read(s.base+Site-10,got,sizeof got)||std::memcmp(got,SiteBytes.data(),sizeof got))throw std::runtime_error("the structure tick's tar call differs");
    if(!s.read(s.base+TarValue,head,sizeof head)||std::memcmp(head,TarValueHead.data(),sizeof head))throw std::runtime_error("the tar value function differs");
    if(!s.read(s.base+Stub,pad,sizeof pad))throw std::runtime_error("the padding is unreadable");
    for(auto c:pad)if(c!=0xcc)throw std::runtime_error("the padding is in use");
    tarOriginal=reinterpret_cast<TarFn>(s.base+TarValue);
    uint8_t stub[12]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};void* target=reinterpret_cast<void*>(hook);std::memcpy(stub+2,&target,8);writeCode(s.base+Stub,stub,12);
    const int32_t rel=int32_t(int64_t(Stub)-int64_t(Site+5));writeCode(s.base+Site+1,&rel,4);   // one store within one cache line
    hooked.store(true,std::memory_order_release);
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the structure tick needs the game");}
#endif

// ---- structstate ----
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    if(w.size()<4||w.size()>5||w[0]!="structstate")return std::nullopt;
    Ask a;
    auto number=[](const std::string& t,double& v){char* end=nullptr;v=std::strtod(t.c_str(),&end);return !t.empty()&&end&&!*end&&std::isfinite(v);};
    if(!number(w[1],a.x)||!number(w[2],a.y)||!number(w[3],a.r)||a.r<=0||a.r>5000)return std::nullopt;
    if(w.size()==5){if(w[4]!="mark")return std::nullopt;a.mark=true;}
    return a;
}
double tilt(const Rotation& m){
#ifdef MUTANT_TARSTRUCTS_TILT_ROW
    const double x=m[3],y=m[4],z=m[5];   // the mutant: the forward row
#else
    const double x=m[6],y=m[7],z=m[8];
#endif
    const double n=std::sqrt(x*x+y*y+z*z);if(!(n>0.5&&n<1.5))return NAN;
    return std::acos(std::clamp(z/n,-1.0,1.0))*180.0/3.14159265358979323846;
}
namespace {
double ground(const Row& r,const Ask& a){const auto& p=r.shownAt?*r.shownAt:r.recordAt;return std::hypot(p[0]-a.x,p[1]-a.y);}
const std::array<double,3>& shown(const Row& r){return r.shownAt?*r.shownAt:r.recordAt;}
const Rotation& shownRot(const Row& r){return r.shownRot?*r.shownRot:r.recordRot;}
}
std::vector<Row> select(const std::vector<Row>& rows,const Ask& a){
    std::vector<Row> v;for(const auto& r:rows)if(ground(r,a)<=a.r)v.push_back(r);
    std::stable_sort(v.begin(),v.end(),[&](const Row& p,const Row& q){return ground(p,a)<ground(q,a);});
    if(v.size()>MaxRows)v.resize(MaxRows);
    return v;
}
Mark markOf(const Row& r){return {shown(r),tilt(shownRot(r))};}
bool changed(const Row& r,const Mark& m){
    const auto& p=shown(r);const double d=std::sqrt((p[0]-m.at[0])*(p[0]-m.at[0])+(p[1]-m.at[1])*(p[1]-m.at[1])+(p[2]-m.at[2])*(p[2]-m.at[2]));
    const double t=tilt(shownRot(r));
    return d>ChangedM||!(std::fabs(t-m.tilt)<=ChangedDeg);
}
std::string askLine(const Ask& a,const std::string& hook,uint64_t sparedN,size_t circles,size_t marked){
    ms::Words w;w.put("row",std::string("ask")).put("x",ms::fixed(a.x)).put("y",ms::fixed(a.y)).put("r",ms::fixed(a.r)).put("hook",hook)
        .put("spared",std::to_string(sparedN)).put("circles",std::to_string(circles)).put("marked",std::to_string(marked));
    return w.line("STRUCTSTATE");
}
std::string rowLine(const Row& r,const Ask& a,const std::map<uint32_t,Mark>& marks){
    const auto& p=shown(r);const auto& m=shownRot(r);const bool has=r.shownAt.has_value();
    ms::Words w;w.put("row",std::string("struct")).put("id",std::to_string(r.id)).put("type",std::to_string(r.type)).put("category",std::to_string(r.category))
        .put("owner",std::to_string(r.owner)).put("state",std::to_string(r.state)).put("level",std::to_string(r.level))
        .put("x",ms::fixed(p[0])).put("y",ms::fixed(p[1])).put("z",ms::fixed(p[2])).put("dist",ms::fixed(ground(r,a)))
        .put("up_x",ms::fixed(m[6],3)).put("up_y",ms::fixed(m[7],3)).put("up_z",ms::fixed(m[8],3)).put("tilt",ms::num(tilt(m)))
        .put("sink_m",has?ms::num(r.recordAt[2]-p[2],2):ms::Value{})
        .put("in_tar",r.inTar?ms::Value(*r.inTar?"1":"0"):ms::Value{}).put("durability",ms::num(r.durability,0));
    auto k=marks.find(r.id);
    if(k==marks.end())w.put("moved_m",ms::Value{}).put("tilt_change",ms::Value{}).put("changed",ms::Value{});
    else{const auto& q=k->second;
        w.put("moved_m",ms::num(std::sqrt((p[0]-q.at[0])*(p[0]-q.at[0])+(p[1]-q.at[1])*(p[1]-q.at[1])+(p[2]-q.at[2])*(p[2]-q.at[2])),2))
         .put("tilt_change",ms::num(std::fabs(tilt(m)-q.tilt)))
         .put("changed",std::string(changed(r,q)?"1":"0"));}
    return w.line("STRUCTSTATE");
}
std::string endLine(const std::vector<Row>& rows,const std::map<uint32_t,Mark>& marks){
    size_t tar=0,moved=0;
    for(const auto& r:rows){tar+=r.inTar.value_or(false);auto k=marks.find(r.id);if(k!=marks.end()&&changed(r,k->second))++moved;}
    ms::Words w;w.put("row",std::string("end")).put("structures",std::to_string(rows.size())).put("in_tar",std::to_string(tar)).put("changed",std::to_string(moved));
    return w.line("STRUCTSTATE");
}
}
