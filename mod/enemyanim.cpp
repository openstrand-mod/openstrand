#include "enemyanim.h"
#include "gamelayout.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <set>
namespace mod::enemyanim {
namespace {
constexpr double Pi=3.14159265358979323846;
constexpr size_t HeaderBytes=2,FixedBytes=7+12+2+4+1+1+1+1+1;
size_t valueBytes(Kind k){return k==Kind::Bool?1:4*words(k);}
bool finite(const Vec3& v){for(double c:v)if(!std::isfinite(c)||std::fabs(c)>PositionMax)return false;return true;}
bool valid(const Sample& s){
    if(s.key==0||s.key>KeyMax)return false;
    if(!finite(s.at)||(s.aim&&!finite(s.aimAt)))return false;
    if(!std::isfinite(s.heading)||std::fabs(s.heading)>Pi+1e-6)return false;
    if(s.values.size()>255||s.rose.size()>255)return false;
    if(s.blocks.size()>BlocksMax)return false;
    {int pb=-1;for(const auto& b:s.blocks){if(int(b.id)<=pb||b.bytes.empty()||b.bytes.size()>BlockBytesMax)return false;pb=b.id;}}
    int prev=-1;
    for(const auto& v:s.values){if(int(v.index)<=prev||v.index>=s.records||uint8_t(v.kind)>KindLast||zero(v.kind,v.raw))return false;prev=v.index;}
    prev=-1;
    for(uint8_t r:s.rose){if(int(r)<=prev||r>=s.records)return false;prev=r;
        for(const auto& v:s.values)if(v.index==r&&v.kind!=Kind::Bool)return false;}
    return true;
}
size_t sizeOf(const Sample& s){size_t n=FixedBytes+s.rose.size()+(s.aim?12:0);for(const auto& b:s.blocks)n+=2+b.bytes.size();for(const auto& v:s.values)n+=2+valueBytes(v.kind);return n;}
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
bool same(Kind k,const Raw& a,const Raw& b){
    if(k==Kind::Bool)return uint8_t(a[0])==uint8_t(b[0]);
#ifndef MUTANT_ENEMYANIM_VEC_PARTIAL
    for(unsigned i=0;i<words(k);++i)if(a[i]!=b[i])return false;
#else
    if(a[0]!=b[0])return false;   // the mutant: a vector compared by its first word only
#endif
    return true;
}
bool zero(Kind k,const Raw& a){return same(k,a,Raw{});}
bool Value::operator==(const Value& o)const{return index==o.index&&kind==o.kind&&same(kind,raw,o.raw);}
bool Sample::operator==(const Sample& o)const{
    return key==o.key&&at==o.at&&heading==o.heading&&layout==o.layout&&records==o.records&&values==o.values&&rose==o.rose&&aim==o.aim&&(!aim||aimAt==o.aimAt)&&blocks==o.blocks;}
bool Op::operator==(const Op& o)const{return index==o.index&&op==o.op&&kind==o.kind&&raw==o.raw;}
uint32_t layoutHash(const std::vector<std::string>& names){
    uint32_t h=common::Fnv32Basis;
    for(const auto& n:names)h=common::fnv1a32(n+'\0',h);
    return h;
}
void Gather::add(const std::vector<Record>& frame){
    bool restart=!have_||frame.size()!=last_.size();
    for(size_t i=0;!restart&&i<frame.size();++i)restart=frame[i].kind!=last_[i].kind;
    if(restart)rose_.assign(frame.size(),false);
    else{
#ifndef MUTANT_ENEMYANIM_ROSE_LOST
        for(size_t i=0;i<frame.size();++i)if(frame[i].kind==Kind::Bool&&zero(Kind::Bool,last_[i].raw)&&!zero(Kind::Bool,frame[i].raw))rose_[i]=true;
#endif
    }
    last_=frame;have_=true;
}
Sample Gather::take(uint64_t key,const Vec3& at,double heading,uint32_t layout){
    Sample s;s.key=key;s.at=at;s.heading=heading;s.layout=layout;
    const size_t n=std::min(last_.size(),RecordsMax);
    s.records=uint8_t(n);
    for(size_t i=0;i<n;++i){
        const auto& r=last_[i];
        if(uint8_t(r.kind)<=KindLast&&!zero(r.kind,r.raw)){Value v;v.index=uint8_t(i);v.kind=r.kind;
            for(unsigned w=0;w<words(r.kind);++w)v.raw[w]=r.raw[w];
            if(r.kind==Kind::Bool)v.raw[0]=uint8_t(r.raw[0]);
            s.values.push_back(v);}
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
        for(const auto& v:s->values){o.push_back(v.index);o.push_back(uint8_t(v.kind));
            if(v.kind==Kind::Bool)o.push_back(uint8_t(v.raw[0]));else for(unsigned w=0;w<words(v.kind);++w)put(o,v.raw[w],4);}
        o.push_back(uint8_t(s->rose.size()));for(uint8_t r:s->rose)o.push_back(r);
#ifndef MUTANT_ENEMYANIM_AIM_LOST
        o.push_back(s->aim?1:0);if(s->aim)for(double c:s->aimAt)put(o,uint32_t(cm(c)),4);
#else
        o.push_back(0);   // the mutant: the aim point never said
#endif
#ifndef MUTANT_ENEMYANIM_BLOCKS_LOST
        o.push_back(uint8_t(s->blocks.size()));for(const auto& b:s->blocks){o.push_back(b.id);o.push_back(uint8_t(b.bytes.size()));o.insert(o.end(),b.bytes.begin(),b.bytes.end());}}
#else
        o.push_back(0);}   // the mutant: no block said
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
        if(!r.has(FixedBytes-2))return std::nullopt;
        Sample s;s.key=r.get(7);
        for(double& c:s.at)c=double(int32_t(uint32_t(r.get(4))))/100.0;
        s.heading=double(int16_t(uint16_t(r.get(2))))*Pi/32767;
        s.layout=uint32_t(r.get(4));s.records=uint8_t(r.get(1));
        const size_t nv=size_t(r.get(1));
        for(size_t j=0;j<nv;++j){
            if(!r.has(2))return std::nullopt;
            Value v;v.index=uint8_t(r.get(1));const uint8_t kind=uint8_t(r.get(1));
            if(kind>KindLast)return std::nullopt;
            v.kind=Kind(kind);
            if(!r.has(valueBytes(v.kind)))return std::nullopt;
            if(v.kind==Kind::Bool)v.raw[0]=uint32_t(r.get(1));else for(unsigned w=0;w<words(v.kind);++w)v.raw[w]=uint32_t(r.get(4));
            s.values.push_back(v);}
        if(!r.has(1))return std::nullopt;
        const size_t nr=size_t(r.get(1));
        if(!r.has(nr+1))return std::nullopt;
        for(size_t j=0;j<nr;++j)s.rose.push_back(uint8_t(r.get(1)));
        const uint64_t aim=r.get(1);if(aim>1)return std::nullopt;
        if(aim){if(!r.has(12))return std::nullopt;s.aim=true;for(double& c:s.aimAt)c=double(int32_t(uint32_t(r.get(4))))/100.0;}
        if(!r.has(1))return std::nullopt;
        const size_t nb=size_t(r.get(1));
        for(size_t j=0;j<nb;++j){if(!r.has(2))return std::nullopt;Sample::Block b;b.id=uint8_t(r.get(1));const size_t len=size_t(r.get(1));
            if(!r.has(len))return std::nullopt;b.bytes.assign(r.p+r.i,r.p+r.i+len);r.i+=len;s.blocks.push_back(std::move(b));}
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
std::vector<Op> plan(const Sample& s,const std::vector<Record>& dest,bool pulses,const std::vector<bool>* skip){
    std::vector<Op> ops;
    if(dest.size()!=s.records)return ops;
    std::vector<const Value*> want(s.records,nullptr);
    for(const auto& v:s.values)if(v.index<s.records)want[v.index]=&v;
    auto skipped=[&](size_t i){return skip&&i<skip->size()&&(*skip)[i];};
    for(size_t i=0;i<s.records;++i){
        if(skipped(i))continue;
        const Kind k=dest[i].kind;if(uint8_t(k)>KindLast)continue;
#ifndef MUTANT_ENEMYANIM_KIND_FROM_SAMPLE
        if(want[i]&&want[i]->kind!=k)continue;   // not the receiver's type: a layout the hash missed
        const Raw v=want[i]?want[i]->raw:Raw{};
        if(same(k,v,dest[i].raw))continue;
        Op o;o.index=uint8_t(i);o.op=OpKind::Set;o.kind=k;o.raw=v;ops.push_back(o);
#else
        const Kind wk=want[i]?want[i]->kind:Kind::Float;   // the mutant: a cleared record written as a float, whatever it is
        const Raw v=want[i]?want[i]->raw:Raw{};
        if(same(wk,v,dest[i].raw))continue;
        Op o;o.index=uint8_t(i);o.op=OpKind::Set;o.kind=wk;o.raw=v;ops.push_back(o);
#endif
    }
#ifndef MUTANT_ENEMYANIM_NO_PULSE
    if(pulses)for(uint8_t i:s.rose)if(i<s.records&&dest[i].kind==Kind::Bool&&!want[i]&&!skipped(i)){Op o;o.index=i;o.op=OpKind::Pulse;o.kind=Kind::Bool;o.raw[0]=1;ops.push_back(o);}
#endif
    return ops;
}
namespace {
bool word(const discovery::Sampler& s,uint64_t at,uint64_t& v){v=0;return at&&at<0x800000000000ULL&&s.read(at,&v,8);}
// Whether `part` is one of the entity's components (count +0x90, array +0x98, bounded as animBind reads them).
bool component(const discovery::Sampler& s,uint64_t entity,uint64_t part){
    uint32_t n=0;uint64_t list=0;
    if(!part||!s.read(entity+game::Entity::ComponentCount,&n,4)||n>4096||!word(s,entity+game::Entity::Components,list))return false;
    for(uint32_t i=0;i<n;++i){uint64_t c=0;if(word(s,list+8*i,c)&&c==part)return true;}
    return false;
}
}
bool quickBound(const discovery::Sampler& s,const Bound& k,uint64_t entityNow,const Parts& p){
    uint64_t v=0,owner=0;
    if(!k.actor||!entityNow||k.entity!=entityNow)return false;
    if(!k.manager||!word(s,k.manager,v)||v!=p.animator||!word(s,k.manager+0x48,owner)||owner!=k.entity)return false;
    if(k.weapon&&(!word(s,k.weapon,v)||v!=p.weapon))return false;
#ifndef MUTANT_ENEMYANIM_QUICK_AIM
    if(k.aimBody&&(!word(s,k.aimBody-0x10,v)||v!=k.aimHead))return false;
#endif
    return true;
}
bool fullDue(uint64_t now,uint64_t checkedAt){
#ifndef MUTANT_ENEMYANIM_FULL_NEVER
    return !checkedAt||now<checkedAt||now>=checkedAt+FullCheckMs;
#else
    (void)now;return !checkedAt;
#endif
}
bool stillBound(const discovery::Sampler& s,const Bound& k,uint64_t entityNow,uint64_t aimBodyNow,const Parts& p){
    uint64_t v=0,owner=0;
#ifndef MUTANT_ENEMYANIM_STALE_ENTITY
    if(!k.actor||!entityNow||k.entity!=entityNow)return false;
#else
    if(!k.actor||!k.entity)return false;
#endif
#ifndef MUTANT_ENEMYANIM_STALE_MANAGER
    if(!k.manager||!word(s,k.manager,v)||v!=p.animator||!word(s,k.manager+0x48,owner)||owner!=k.entity||!component(s,k.entity,k.manager))return false;
#else
    if(!k.manager)return false;
#endif
#ifndef MUTANT_ENEMYANIM_STALE_WEAPON
    if(k.weapon&&(!word(s,k.weapon,v)||v!=p.weapon||!component(s,k.entity,k.weapon)))return false;
#endif
#ifndef MUTANT_ENEMYANIM_STALE_AIM
    if(k.aimBody!=aimBodyNow)return false;
#endif
    return true;
}
}
