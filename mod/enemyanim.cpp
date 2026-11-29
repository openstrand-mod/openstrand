#include "enemyanim.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <set>
namespace mod::enemyanim {
namespace {
constexpr double Pi=3.14159265358979323846;
constexpr size_t HeaderBytes=2,FixedBytes=7+12+2+4+1+1+1+1;
bool valid(const Sample& s){
    if(s.key==0||s.key>KeyMax)return false;
    for(double c:s.at)if(!std::isfinite(c)||std::fabs(c)>PositionMax)return false;
    if(s.aim)for(double c:s.aimAt)if(!std::isfinite(c)||std::fabs(c)>PositionMax)return false;
    if(!std::isfinite(s.heading)||std::fabs(s.heading)>Pi+1e-6)return false;
    if(s.values.size()>255||s.rose.size()>255)return false;
    int prev=-1;
    for(const auto& v:s.values){if(int(v.first)<=prev||v.first>=s.records||v.second==0)return false;prev=v.first;}
    prev=-1;
    for(uint8_t r:s.rose){if(int(r)<=prev||r>=s.records)return false;prev=r;}
    return true;
}
size_t sizeOf(const Sample& s){return FixedBytes+5*s.values.size()+s.rose.size()+(s.aim?12:0);}
void put(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
int32_t cm(double m){return int32_t(std::lround(m*100));}
int16_t quant(double h){
#ifndef MUTANT_ENEMYANIM_HEADING
    long q=std::lround(h*32767/Pi);
#else
    long q=std::lround(-h*32767/(2*Pi));   // the mutant: the wrong sign and scale
#endif
    return int16_t(std::max(-32767L,std::min(32767L,q)));
}
struct Reader {
    const uint8_t* p;size_t n,i=0;
    bool has(size_t k)const{return n-i>=k;}
    uint64_t get(int k){uint64_t v=0;for(int j=0;j<k;++j)v|=uint64_t(p[i++])<<(8*j);return v;}
};
}
bool Sample::operator==(const Sample& o)const{
    return key==o.key&&at==o.at&&heading==o.heading&&layout==o.layout&&records==o.records&&values==o.values&&rose==o.rose&&aim==o.aim&&(!aim||aimAt==o.aimAt);}
bool Op::operator==(const Op& o)const{return index==o.index&&kind==o.kind&&raw==o.raw;}
uint32_t layoutHash(const std::vector<std::string>& names){
    uint32_t h=2166136261u;
    for(const auto& n:names){for(unsigned char c:n){h^=c;h*=16777619u;}h^=0;h*=16777619u;}
    return h;
}
void Gather::add(const std::vector<uint32_t>& raw){
    if(!have_||raw.size()!=last_.size()){rose_.assign(raw.size(),false);}
    else{
#ifndef MUTANT_ENEMYANIM_ROSE_LOST
        for(size_t i=0;i<raw.size();++i)if(last_[i]==0&&raw[i]==1)rose_[i]=true;
#endif
    }
    last_=raw;have_=true;
}
Sample Gather::take(uint64_t key,const Vec3& at,double heading,uint32_t layout){
    Sample s;s.key=key;s.at=at;s.heading=heading;s.layout=layout;
    const size_t n=std::min(last_.size(),RecordsMax);
    s.records=uint8_t(n);
    for(size_t i=0;i<n;++i){
        if(last_[i]!=0)s.values.emplace_back(uint8_t(i),last_[i]);
        if(rose_[i])s.rose.push_back(uint8_t(i));}
    std::fill(rose_.begin(),rose_.end(),false);
    return s;
}
void Gather::reset(){have_=false;last_.clear();rose_.clear();}
std::vector<uint8_t> encode(const std::vector<Sample>& in,size_t budget){
    std::set<uint64_t> keys;
    for(const auto& s:in){if(!valid(s)||!keys.insert(s.key).second)throw std::invalid_argument("enemyanim: sample the wire cannot carry");}
#ifndef MUTANT_ENEMYANIM_BUDGET
    budget=std::min(budget,PayloadMax);
#else
    budget=size_t(-1);   // the mutant: no limit
#endif
    size_t used=HeaderBytes;std::vector<const Sample*> use;
    for(const auto& s:in){const size_t z=sizeOf(s);if(use.size()<255&&used+z<=budget){used+=z;use.push_back(&s);}}
    if(use.empty())return {};
    std::vector<uint8_t> o;o.push_back(Version);o.push_back(uint8_t(use.size()));
    for(const Sample* s:use){
        put(o,s->key,7);
        for(double c:s->at)put(o,uint32_t(cm(c)),4);
        put(o,uint16_t(quant(s->heading)),2);put(o,s->layout,4);
        o.push_back(s->records);o.push_back(uint8_t(s->values.size()));
        for(const auto& v:s->values){o.push_back(v.first);put(o,v.second,4);}
        o.push_back(uint8_t(s->rose.size()));for(uint8_t r:s->rose)o.push_back(r);
#ifndef MUTANT_ENEMYANIM_AIM_LOST
        o.push_back(s->aim?1:0);if(s->aim)for(double c:s->aimAt)put(o,uint32_t(cm(c)),4);}
#else
        o.push_back(0);}   // the mutant: the aim point never said
#endif
    return o;
}
std::optional<std::vector<Sample>> decode(const uint8_t* p,size_t n){
    if(!p||n<HeaderBytes)return std::nullopt;
    Reader r{p,n};
    if(r.get(1)!=Version)return std::nullopt;
    const size_t count=size_t(r.get(1));
    if(count==0)return std::nullopt;
    std::vector<Sample> out;std::set<uint64_t> keys;
    for(size_t k=0;k<count;++k){
        if(!r.has(FixedBytes-1))return std::nullopt;
        Sample s;s.key=r.get(7);
        for(double& c:s.at)c=double(int32_t(uint32_t(r.get(4))))/100.0;
        s.heading=double(int16_t(uint16_t(r.get(2))))*Pi/32767;
        s.layout=uint32_t(r.get(4));s.records=uint8_t(r.get(1));
        const size_t nv=size_t(r.get(1));
        if(!r.has(nv*5+1))return std::nullopt;
        for(size_t j=0;j<nv;++j){const uint8_t i=uint8_t(r.get(1));const uint32_t v=uint32_t(r.get(4));s.values.emplace_back(i,v);}
        const size_t nr=size_t(r.get(1));
        if(!r.has(nr))return std::nullopt;
        for(size_t j=0;j<nr;++j)s.rose.push_back(uint8_t(r.get(1)));
        if(!r.has(1))return std::nullopt;
        const uint64_t aim=r.get(1);if(aim>1)return std::nullopt;
        if(aim){if(!r.has(12))return std::nullopt;s.aim=true;for(double& c:s.aimAt)c=double(int32_t(uint32_t(r.get(4))))/100.0;}
#ifndef MUTANT_ENEMYANIM_DECODE_LOOSE
        if(!valid(s))return std::nullopt;
#else
        { Sample t=s;t.records=255;if(!valid(t))return std::nullopt; }   // the mutant: indices not checked against records
#endif
        if(!keys.insert(s.key).second)return std::nullopt;
        out.push_back(std::move(s));}
    if(r.i!=n)return std::nullopt;
    return out;
}
std::vector<Op> plan(const Sample& s,const std::vector<uint32_t>& dest,bool pulses,const std::vector<bool>* skip){
    std::vector<Op> ops;
    if(dest.size()!=s.records)return ops;
    std::vector<uint32_t> want(s.records,0);
    for(const auto& v:s.values)if(v.first<s.records)want[v.first]=v.second;
    auto skipped=[&](size_t i){return skip&&i<skip->size()&&(*skip)[i];};
    for(size_t i=0;i<s.records;++i){
        if(skipped(i))continue;
        const uint32_t v=want[i],d=dest[i];
        if(v==d)continue;
        Op o;o.index=uint8_t(i);
        if(v==1){o.kind=OpKind::Bool;o.raw=1;}
        else if(v!=0){o.kind=OpKind::Float;o.raw=v;}
#ifndef MUTANT_ENEMYANIM_ZERO_FLOAT
        else if(d==1){o.kind=OpKind::Bool;o.raw=0;}
#endif
        else{o.kind=OpKind::Float;o.raw=0;}
        ops.push_back(o);}
#ifndef MUTANT_ENEMYANIM_NO_PULSE
    if(pulses)for(uint8_t i:s.rose)if(i<s.records&&want[i]==0&&!skipped(i)){Op o;o.index=i;o.kind=OpKind::Pulse;o.raw=1;ops.push_back(o);}
#endif
    return ops;
}
}
