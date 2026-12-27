#include "gearlook.h"
#include "../common/hash.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>
static_assert(mod::gearlook::WireType==mod::gear::GearWireType,"gear looks ride in the gear state");
namespace mod::gearlook {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
bool isVtable(const discovery::Sampler& s,uint64_t object,uint64_t rva){uint64_t v=0;return q(s,object,v)&&v==s.base+rva;}
// The payload bits of one event: the ref's low word, three centimetre fields of 22 bits and the yaw's 15 bits.
constexpr unsigned PosBits=22,YawBits=15,PayloadBits=32+3*PosBits+YawBits;
constexpr double Pi=3.14159265358979323846;
struct Bits {
    uint8_t b[16]{};unsigned n=0;
    void put(uint64_t v,unsigned w){for(unsigned i=0;i<w;++i,++n)if(v>>i&1)b[n/8]|=uint8_t(1u<<(n%8));}
    uint64_t get(unsigned w){uint64_t v=0;for(unsigned i=0;i<w;++i,++n)if(b[n/8]>>(n%8)&1)v|=1ull<<i;return v;}
};
ds::CargoEvent event(uint64_t mark,uint32_t item,Bits bits){
    ds::CargoEvent e;e.type=WireType;e.item=item;Bits r=bits;r.n=0;
    e.ref=mark|r.get(32);
    for(unsigned k=0;k<3;++k)e.position[k]=double(r.get(PosBits))/100.;
    e.yaw=double(r.get(YawBits))*Pi/32767.;
    return e;
}
Bits payload(const ds::CargoEvent& e){
    Bits bits;bits.put(e.ref&0xffffffffu,32);
    for(unsigned k=0;k<3;++k)bits.put(uint64_t(std::llround(e.position[k]*100)),PosBits);
    bits.put(uint64_t(std::llround(e.yaw*32767./Pi)),YawBits);
    bits.n=0;return bits;
}
void normalise(Piece& p){
    std::sort(p.variations.begin(),p.variations.end());p.variations.erase(std::unique(p.variations.begin(),p.variations.end()),p.variations.end());
    std::sort(p.vars.begin(),p.vars.end(),[](const Var& a,const Var& b){return std::make_pair(a.hash,a.part)<std::make_pair(b.hash,b.part);});
}
bool varOk(const Var& v){
    if(v.count<1||v.count>4||v.part>MaxPartsMask||!v.hash)return false;
    for(unsigned i=0;i<4;++i){
        if((v.half[i]>>10&0x1f)==0x1f)return false;                  // not finite
        if(i>=v.count&&v.half[i])return false;                      // the spare values are zero
    }
    return true;
}
// The applied variation components of an entity: (id, component, resource).
struct Applied {uint64_t id,component,resource;};
std::vector<Applied> appliedOf(const discovery::Sampler& s,uint64_t e){
    std::vector<Applied> out;uint32_t n=0;uint64_t array=0;
    if(!e||!s.read(e+gear::ComponentCount,&n,4)||!q(s,e+gear::ComponentArray,array)||!array||n>gear::MaxComponents)return out;
    for(uint32_t i=0;i<n;++i){
        uint64_t c=0,owner=0,res=0;uint8_t applied=0;uint8_t guid[16];
        if(!q(s,array+8*i,c)||!c||!isVtable(s,c,VariationVtable))continue;
#ifndef MUTANT_GEARLOOK_OWNER
        if(!q(s,c+ComponentOwner,owner)||owner!=e)continue;
#endif
        if(!q(s,c+ComponentResource,res)||!res||!isVtable(s,res,VariationResourceVtable))continue;
        if(!s.read(c+VariationApplied,&applied,1)||!applied||!s.read(res+ResourceGuid,guid,16))continue;
        out.push_back({guidId(guid),c,res});
    }
    return out;
}
std::vector<Var> liveVars(const discovery::Sampler& s,uint64_t e){
    std::vector<Var> out;uint64_t apd=0,sv=0,back=0,owner=0,array=0;int32_t n=0;
    if(!q(s,e+EntityApd,apd)||!apd||!isVtable(s,apd,ApdVtable)||!q(s,apd+ApdOwner,owner)||owner!=e)return out;
    if(!q(s,apd+ApdSv,sv)||!sv||!isVtable(s,sv,SvVtable)||!q(s,sv+SvApd,back)||back!=apd)return out;
    if(!s.read(sv+SvCount,&n,4)||n<=0||n>int32_t(MaxLiveEntries)||!q(s,sv+SvEntries,array)||!array)return out;
    std::vector<uint8_t> buf(size_t(n)*SvEntrySize);
    if(!s.read(array,buf.data(),buf.size()))return out;
    for(int32_t i=0;i<n;++i){
        const uint8_t* p=buf.data()+size_t(i)*SvEntrySize;uint64_t key;uint32_t hash;float v[4];
        std::memcpy(&key,p,8);std::memcpy(&hash,p+8,4);std::memcpy(v,p+SvEntryValues,16);
        uint8_t count=p[0x1c],removed=p[0x20];
#ifndef MUTANT_GEARLOOK_REMOVED_ENTRY
        if(removed)continue;
#endif
        if(count<1||count>4)continue;
#ifndef MUTANT_GEARLOOK_EXCLUDE
        if(hash==HashDither||hash==HashSuit)continue;
#endif
        Var x;x.hash=hash;x.part=uint16_t(key>>32>>18&0x1ff);x.count=count;bool ok=true;
        for(unsigned k=0;k<count;++k){auto h=toHalf(v[k]);if(!h){ok=false;break;}x.half[k]=*h;}
        if(!ok||!varOk(x))continue;
        auto same=std::find_if(out.begin(),out.end(),[&](const Var& o){return o.sameKey(x);});
        if(same!=out.end())*same=x;else out.push_back(x);
    }
    std::sort(out.begin(),out.end(),[](const Var& a,const Var& b){return std::make_pair(a.hash,a.part)<std::make_pair(b.hash,b.part);});
    return out;
}
}
std::optional<uint16_t> toHalf(float f){
    if(!std::isfinite(f)||std::fabs(f)>65504.f)return std::nullopt;
    uint32_t x;std::memcpy(&x,&f,4);
    uint32_t sign=x>>16&0x8000u;int32_t exp=int32_t(x>>23&0xff)-127+15;uint32_t man=x&0x7fffffu;
    if(exp>=31)return uint16_t(sign|0x7bffu);   // rounded up past the largest half: the largest
    if(exp<=0){
        if(exp<-10)return uint16_t(sign);
        man|=0x800000u;uint32_t shift=uint32_t(14-exp);uint32_t h=man>>shift;uint32_t rest=man&((1u<<shift)-1),half=1u<<(shift-1);
        if(rest>half||(rest==half&&(h&1)))++h;
        return uint16_t(sign|h);
    }
    uint32_t h=sign|uint32_t(exp)<<10|man>>13;uint32_t rest=man&0x1fffu;
    if(rest>0x1000u||(rest==0x1000u&&(h&1)))++h;
    if((h&0x7fffu)>=0x7c00u)h=sign|0x7bffu;
    return uint16_t(h);
}
float fromHalf(uint16_t h){
    float sign=h&0x8000u?-1.f:1.f;int exp=h>>10&0x1f;float man=float(h&0x3ffu);
    if(!exp)return sign*std::ldexp(man,-24);
    if(exp==31)return sign*65504.f;
    return sign*std::ldexp(1.f+man/1024.f,exp-15);
}
uint64_t guidId(const uint8_t guid[16]){return common::fnv1a64Bytes(guid,16);}
const char* tierName(Tier t){switch(t){case Tier::Calm:return "calm";case Tier::Uneasy:return "uneasy";case Tier::Stressed:return "stressed";case Tier::Out:return "not working";}return "?";}
Tier tierOf(const Bb& b,Tier prev){
    if(!(b.flags&FlagPod)||(b.flags&FlagBlack))return Tier::Out;
    if(b.pct==PctUnknown)return Tier::Calm;
#ifndef MUTANT_GEARLOOK_TIER_HYST
    if(b.pct>=70||(prev==Tier::Stressed&&b.pct>=65))return Tier::Stressed;
    if(b.pct>=35||((prev==Tier::Uneasy||prev==Tier::Stressed)&&b.pct>=30))return Tier::Uneasy;
#else
    if(b.pct>=70)return Tier::Stressed;
    if(b.pct>=35)return Tier::Uneasy;
#endif
    return Tier::Calm;
}
Light lightOf(Tier t){
    Light l;l.on=true;
    switch(t){
    case Tier::Calm:l.rgb[0]=1.0f;l.rgb[1]=0.55f;l.rgb[2]=0.15f;l.intensity=1.0f;break;
    case Tier::Uneasy:l.rgb[0]=1.0f;l.rgb[1]=0.30f;l.rgb[2]=0.05f;l.intensity=1.5f;break;
    case Tier::Stressed:l.rgb[0]=1.0f;l.rgb[1]=0.04f;l.rgb[2]=0.02f;l.intensity=2.5f;break;
    case Tier::Out:break;
    }
    return l;
}
std::vector<Var> lightVars(const Light& l){
    std::vector<Var> out;if(!l.on)return out;
    Var c;c.hash=HashLightColour;c.count=3;for(unsigned i=0;i<3;++i)c.half[i]=toHalf(l.rgb[i]).value_or(0);
    Var i;i.hash=HashLightIntensity;i.count=1;i.half[0]=toHalf(l.intensity).value_or(0);
    out.push_back(c);out.push_back(i);return out;
}
std::optional<Piece> readPiece(const discovery::Sampler& s,uint64_t entity,uint8_t index){
    if(!entity||index>=gear::MaxPieces)return std::nullopt;
    Piece p;p.index=index;
    for(auto& a:appliedOf(s,entity))p.variations.push_back(a.id);
    p.vars=liveVars(s,entity);
#ifndef MUTANT_GEARLOOK_POD_LIGHT
    // The pod's lights are not its look: the inside one follows the BB (Bb above), the bottom one a copy already has. Sent as
    // values they also took three of the MaxVars places and two real ones were cut (live e7-apply4).
    if(isPodEntity(s,entity))p.vars.erase(std::remove_if(p.vars.begin(),p.vars.end(),[](const Var& v){
        return v.hash==HashLightColour||v.hash==HashLightIntensity||v.hash==HashBottomLightColour||v.hash==HashBottomLightIntensity;}),p.vars.end());
#endif
    normalise(p);
    if(p.variations.size()>MaxVariations)p.variations.resize(MaxVariations);
    if(p.vars.size()>MaxVars)p.vars.resize(MaxVars);
    return p;
}
bool isPodEntity(const discovery::Sampler& s,uint64_t entity){
    uint32_t n=0;uint64_t array=0;
    if(!entity||!s.read(entity+gear::ComponentCount,&n,4)||!q(s,entity+gear::ComponentArray,array)||!array||n>gear::MaxComponents)return false;
    for(uint32_t i=0;i<n;++i){uint64_t c=0;if(q(s,array+8*i,c)&&c&&isVtable(s,c,PodVtable))return true;}
    return false;
}
std::optional<uint64_t> stressAt(const discovery::Sampler& s,uint64_t porter){
    uint64_t params=0,owner=0;if(!porter||!q(s,porter+PorterParams,params)||!params||!isVtable(s,params,ParamsVtable)||!q(s,params+ComponentOwner,owner)||owner!=porter)return std::nullopt;
    return params+ParamStress;}
Worries worries(const discovery::Sampler& s,uint64_t porter){
    Worries w;const auto stress=stressAt(s,porter);if(!stress)return w;
    const uint64_t params=*stress-ParamStress;int32_t n=0;uint64_t list=0;
    if(!s.read(params+ParamWorries,&n,4)||n<0||n>WorriesMost)return w;
    if(n&&(!q(s,params+ParamWorryList,list)||!list))return w;
    w.lock=params+ParamWorryLock;
    for(int32_t i=0;i<n;++i){const uint64_t e=list+uint64_t(i)*WorryBytes;uint8_t soothes=1;Worry x;x.at=e+WorryLeft;
        if(!s.read(e,&x.kind,4)||!s.read(e+WorrySoothes,&soothes,1)||!s.read(e+WorryRate,&x.rate,4)||!s.read(e+WorryLeft,&x.left,4)){w.lock=0;w.all.clear();return w;}
        if(!soothes&&x.left>0)w.all.push_back(x);}
    return w;}
std::optional<Bb> readBb(const discovery::Sampler& s,uint64_t porter){
    uint64_t params=0,inv=0,owner=0,pod=0;float stress=0,max=0;uint8_t black=0;
    if(!q(s,porter+PorterParams,params)||!params||!isVtable(s,params,ParamsVtable)||!q(s,params+ComponentOwner,owner)||owner!=porter)return std::nullopt;
    if(!q(s,porter+PorterInventory,inv)||!inv||!isVtable(s,inv,gear::InventoryVtable)||!q(s,inv+ComponentOwner,owner)||owner!=porter)return std::nullopt;
    if(!q(s,inv+InventoryPod,pod)||pod<=EntityReference)return std::nullopt;   // no pod: no BB to show
#ifndef MUTANT_GEARLOOK_POD_REFERENCE
    pod-=EntityReference;
#endif
    if(!isPodEntity(s,pod))return std::nullopt;
    Bb b;b.flags=FlagPod;
    if(s.read(inv+InventoryBlack,&black,1)&&(black&BlackMask))b.flags|=FlagBlack;
    if(!s.read(params+ParamStress,&stress,4)||!s.read(params+ParamMax,&max,4)||!std::isfinite(stress)||!std::isfinite(max)||max<=0)return b;
    double r=std::min(1.0,std::max(0.0,double(stress)/max));
#ifndef MUTANT_GEARLOOK_PCT_STEP
    b.pct=uint8_t(std::lround(r*20)*5);        // steps of 5 percent: a stress that creeps does not resend the set
#else
    b.pct=uint8_t(std::lround(r*100));
#endif
    return b;
}
Looks read(const discovery::Sampler& s,const std::vector<uint64_t>& sources,uint64_t porter){
    Looks l;
    for(size_t i=0;i<sources.size()&&i<gear::MaxPieces;++i)
        if(auto p=readPiece(s,sources[i],uint8_t(i));p&&!p->empty())l.pieces.push_back(std::move(*p));
    l.bb=readBb(s,porter);
    return l;
}
std::map<uint64_t,uint64_t> resourcesOf(const discovery::Sampler& s,const std::vector<uint64_t>& entities){
    std::map<uint64_t,uint64_t> out;
    auto take=[&](uint64_t res){uint8_t guid[16];if(res&&isVtable(s,res,VariationResourceVtable)&&s.read(res+ResourceGuid,guid,16))out.emplace(guidId(guid),res);};
    for(uint64_t e:entities){
        uint32_t n=0;uint64_t array=0;
        if(!e||!s.read(e+gear::ComponentCount,&n,4)||!q(s,e+gear::ComponentArray,array)||!array||n>gear::MaxComponents)continue;
        for(auto& a:appliedOf(s,e))take(a.resource);
        for(uint32_t i=0;i<n;++i){
            uint64_t c=0,owner=0,res=0;
            if(!q(s,array+8*i,c)||!c||!q(s,c+ComponentOwner,owner)||owner!=e||!q(s,c+ComponentResource,res)||!res)continue;
            uint8_t buf[0x200];if(!s.read(res,buf,sizeof buf))continue;
            for(size_t k=0;k+8<=sizeof buf;k+=8){
                uint64_t v;std::memcpy(&v,buf+k,8);take(v);
                if(k+16<=sizeof buf){
                    uint32_t cnt,cap;uint64_t data;std::memcpy(&cnt,buf+k,4);std::memcpy(&cap,buf+k+4,4);std::memcpy(&data,buf+k+8,8);
                    if(cnt>=1&&cnt<=64&&cap>=cnt&&cap<=4096&&data>0x10000&&!(data&7)){
                        uint64_t el[64];
                        if(s.read(data,el,8ull*cnt)&&isVtable(s,el[0],VariationResourceVtable))for(uint32_t j=0;j<cnt;++j)take(el[j]);
                    }
                }
            }
        }
    }
    return out;
}
namespace {
// The entity's own ArtPartsData (vtable, owner), 0 when it does not check out.
uint64_t apdOf(const discovery::Sampler& s,uint64_t e){
    uint64_t apd=0,owner=0;
    return q(s,e+EntityApd,apd)&&apd&&isVtable(s,apd,ApdVtable)&&q(s,apd+ApdOwner,owner)&&owner==e?apd:0;
}
std::optional<uint32_t> partsOf(const discovery::Sampler& s,uint64_t apd){
    int32_t n=0,cap=0;uint64_t data=0;
    if(!apd||!s.read(apd+ApdParts,&n,4)||!s.read(apd+ApdParts+4,&cap,4)||n<0||uint32_t(n)>MaxModelParts||cap<n)return std::nullopt;
    if(n>0&&(!q(s,apd+ApdPartArray,data)||!data))return std::nullopt;
    return uint32_t(n);
}
// What 0x22b32e0 does with data[part]: calls three slots of its vtable. The part must be one of the count, and look like an
// object of the game's (its vtable in the image's data, those slots in its code).
bool partCallable(const discovery::Sampler& s,uint64_t apd,uint16_t part){
    auto n=partsOf(s,apd);
#ifndef MUTANT_GEARLOOK_PART_COUNT
    if(!n||part>=*n)return false;
#else
    if(!n)return false;
#endif
    uint64_t data=0,obj=0,vt=0;
    if(!q(s,apd+ApdPartArray,data)||!q(s,data+8ull*part,obj)||!obj||!q(s,obj,vt)||!s.region(vt,PartSlotKind+8,true))return false;
    for(uint64_t slot:{PartSlotKind,PartSlotA,PartSlotB}){uint64_t f=0;if(!q(s,vt+slot,f)||!s.region(f,1)||s.region(f,1,true))return false;}
    return true;
}
}
std::optional<uint32_t> modelParts(const discovery::Sampler& s,uint64_t entity){return entity?partsOf(s,apdOf(s,entity)):std::nullopt;}
bool partOk(const discovery::Sampler& s,uint64_t entity,uint16_t part){
    const uint64_t apd=entity?apdOf(s,entity):0;
    if(!apd)return false;
    if(part==AllParts)return true;
    return part<=MaxPartsMask&&partCallable(s,apd,part);
}
// ---- The wire ----
namespace {
// ---- The backpack ----
constexpr unsigned TurnBits=11,PlaceBits=15;constexpr float Half=0.70710678f;
void putTurn(Bits& b,std::array<float,4> q){
    unsigned top=0;for(unsigned i=1;i<4;++i)if(std::fabs(q[i])>std::fabs(q[top]))top=i;
    if(q[top]<0)for(auto& x:q)x=-x;
    b.put(top,2);const float most=float((1u<<TurnBits)-1);
    for(unsigned i=0;i<4;++i)if(i!=top)b.put(uint64_t(std::lround(std::clamp((q[i]/Half+1.f)/2.f,0.f,1.f)*most)),TurnBits);}
std::array<float,4> getTurn(Bits& b){
    std::array<float,4> q{};const unsigned top=unsigned(b.get(2));const float most=float((1u<<TurnBits)-1);float n=0;
    for(unsigned i=0;i<4;++i)if(i!=top){q[i]=(float(b.get(TurnBits))/most*2.f-1.f)*Half;n+=q[i]*q[i];}
    q[top]=std::sqrt(std::max(0.f,1.f-n));return q;}
void putPart(Bits& b,const packlook::Parts& p,unsigned countBits,unsigned maskBits){b.put(p.n,countBits);b.put(p.shown,1);if(maskBits)b.put(p.on,maskBits);}
packlook::Parts getPart(Bits& b,unsigned countBits,unsigned maskBits){packlook::Parts p;p.n=uint8_t(b.get(countBits));p.shown=b.get(1)!=0;if(maskBits)p.on=uint32_t(b.get(maskBits));return p;}
void packPart(const packlook::Look& l,std::vector<ds::CargoEvent>& out){
    Bits b;putPart(b,l.pack,6,0);for(const auto& c:l.child)putPart(b,c,4,packlook::MaxChildParts);
    out.push_back(event(MarkPack,l.pack.on,b));}
void packFrame(const packlook::Frame& f,std::vector<ds::CargoEvent>& out){
    for(unsigned g=0;g<packlook::SentJoints/3;++g){Bits b;for(unsigned i=0;i<3;++i)putTurn(b,f.q[3*g+i]);out.push_back(event(MarkPackTurn,g,b));}
    for(unsigned g=0;g<packlook::Moving.size()/2;++g){Bits b;
        for(unsigned i=0;i<2;++i)for(float x:f.t[2*g+i])b.put(uint64_t(std::lround((std::clamp(x,-1.5f,1.5f)+1.5f)*10000.f)),PlaceBits);
        out.push_back(event(MarkPackPlace,g,b));}}
}
std::vector<ds::CargoEvent> encode(const Looks& l,size_t room){
    std::vector<ds::CargoEvent> out;
    auto full=[&]{
#ifndef MUTANT_GEARLOOK_ROOM
        return out.size()>=room;
#else
        return false;
#endif
    };
    if(l.bb&&!full()){Bits b;b.put(l.bb->pct,8);b.put(l.bb->flags,8);out.push_back(event(MarkBb,0,b));}
    if(l.pack&&packlook::sane(*l.pack)&&!full()){
        packPart(*l.pack,out);
#ifndef MUTANT_GEARLOOK_PACK_HALF
        if(l.pack->frame&&out.size()+PackFrameEvents<=room)packFrame(*l.pack->frame,out);
#else
        if(l.pack->frame){packFrame(*l.pack->frame,out);if(out.size()>room)out.resize(room);}
#endif
    }
    for(auto& p:l.pieces){
        if(p.index>=gear::MaxPieces)continue;
        for(uint64_t id:p.variations){
            if(full())return out;
            Bits b;b.put(p.index,5);b.put(id>>32,32);out.push_back(event(MarkVariation,uint32_t(id),b));
        }
        for(auto& v:p.vars){
            if(full())return out;
            if(!varOk(v))continue;
            Bits b;b.put(p.index,5);b.put(v.count,3);b.put(v.part,9);for(unsigned i=0;i<4;++i)b.put(v.half[i],16);
            out.push_back(event(MarkVar,v.hash,b));
        }
    }
    return out;
}
bool isEvent(const ds::CargoEvent& e){
#ifndef MUTANT_GEARLOOK_MARK
    uint64_t mark=e.ref>>32<<32;return e.type==WireType&&(mark==MarkVariation||mark==MarkVar||mark==MarkBb||mark==MarkPack||mark==MarkPackTurn||mark==MarkPackPlace);
#else
    return e.type==WireType&&(e.ref>>32)>=3;
#endif
}
std::optional<Looks> decode(const std::vector<ds::CargoEvent>& events,size_t pieces){
    Looks l;std::map<uint8_t,Piece> by;packlook::Frame frame;unsigned turns=0,places=0;
    for(auto& e:events){
        if(!isEvent(e))return std::nullopt;
        Bits b=payload(e);uint64_t mark=e.ref>>32<<32;
        if(mark==MarkBb){
            Bb bb;bb.pct=uint8_t(b.get(8));bb.flags=uint8_t(b.get(8));
#ifndef MUTANT_GEARLOOK_DECODE_DUP
            if(l.bb)return std::nullopt;
#endif
#ifndef MUTANT_GEARLOOK_DECODE_RANGE
            if((bb.pct>100&&bb.pct!=PctUnknown)||(bb.flags&~(FlagPod|FlagBlack))||!(bb.flags&FlagPod)||e.item)return std::nullopt;
#endif
            l.bb=bb;continue;
        }
        if(mark==MarkPack){
            if(l.pack)return std::nullopt;
            packlook::Look p;p.pack=getPart(b,6,0);p.pack.on=e.item;for(auto& c:p.child)c=getPart(b,4,packlook::MaxChildParts);
            if(!packlook::sane(p))return std::nullopt;
            l.pack=p;continue;}
        if(mark==MarkPackTurn||mark==MarkPackPlace){
            const bool turn=mark==MarkPackTurn;unsigned& seen=turn?turns:places;
            if(e.item>=(turn?packlook::SentJoints/3:packlook::Moving.size()/2)||(seen>>e.item&1))return std::nullopt;
            seen|=1u<<e.item;
            if(turn)for(unsigned i=0;i<3;++i)frame.q[3*e.item+i]=getTurn(b);
            else for(unsigned i=0;i<2;++i)for(float& x:frame.t[2*e.item+i])x=float(b.get(PlaceBits))/10000.f-1.5f;
            continue;}
        unsigned index=unsigned(b.get(5));
#ifndef MUTANT_GEARLOOK_DECODE_RANGE
        if(index>=pieces)return std::nullopt;
#endif
        Piece& p=by[uint8_t(index)];p.index=uint8_t(index);
        if(mark==MarkVariation){
            uint64_t id=uint64_t(b.get(32))<<32|e.item;
#ifndef MUTANT_GEARLOOK_DECODE_DUP
            if(std::find(p.variations.begin(),p.variations.end(),id)!=p.variations.end())return std::nullopt;
#endif
            p.variations.push_back(id);
        }else{
            Var v;v.hash=e.item;v.count=uint8_t(b.get(3));v.part=uint16_t(b.get(9));for(unsigned i=0;i<4;++i)v.half[i]=uint16_t(b.get(16));
#ifndef MUTANT_GEARLOOK_DECODE_RANGE
            if(!varOk(v))return std::nullopt;
#endif
#ifndef MUTANT_GEARLOOK_DECODE_DUP
            if(std::any_of(p.vars.begin(),p.vars.end(),[&](const Var& o){return o.sameKey(v);}))return std::nullopt;
#endif
            p.vars.push_back(v);
        }
#ifndef MUTANT_GEARLOOK_DECODE_RANGE
        if(p.variations.size()>MaxVariations||p.vars.size()>MaxVars)return std::nullopt;
#endif
    }
    for(auto& [i,p]:by){normalise(p);l.pieces.push_back(std::move(p));}
    if(turns||places){
        if(!l.pack||turns!=(1u<<packlook::SentJoints/3)-1||places!=(1u<<packlook::Moving.size()/2)-1)return std::nullopt;   // whole or not at all
        l.pack->frame=frame;if(!packlook::sane(*l.pack))return std::nullopt;}
    return l;
}
bool close(const Looks& a,const Looks& b){
#ifndef MUTANT_GEARLOOK_CREEP
    if(a.bb!=b.bb||a.pieces.size()!=b.pieces.size()||a.pack.has_value()!=b.pack.has_value()||(a.pack&&!packlook::close(*a.pack,*b.pack)))return false;
    for(size_t i=0;i<a.pieces.size();++i){
        const auto &x=a.pieces[i],&y=b.pieces[i];
        if(x.index!=y.index||x.variations!=y.variations||x.vars.size()!=y.vars.size())return false;
        for(size_t j=0;j<x.vars.size();++j){
            const auto &v=x.vars[j],&w=y.vars[j];
            if(!v.sameKey(w)||v.count!=w.count)return false;
            for(unsigned k=0;k<v.count&&k<4;++k)if(std::fabs(fromHalf(v.half[k])-fromHalf(w.half[k]))>CreepStep)return false;
        }
    }
    return true;
#else
    return a==b;
#endif
}
bool Sender::due(const std::optional<Looks>& read,uint64_t now,bool resend){
    if(!read)return false;
    if(!exact_||*read!=*exact_){exact_=read;exactSince_=now;}
    if(!candidate_||!close(*read,*candidate_)){candidate_=read;since_=now;}
#ifndef MUTANT_GEARLOOK_STABLE
    if(now-since_<Stable)return false;
#endif
    bool changed=!sent_||!close(*read,*sent_);
#ifndef MUTANT_GEARLOOK_EXACT_REST
    if(sent_&&now-exactSince_>=ExactMs&&*read!=*sent_)changed=true;
#endif
    if(!resend&&!changed)return false;
    sent_=read;return true;
}
// ---- Dressing ----
bool Dress::piece(const Target& t,State& st,Api& api,uint64_t now,const std::function<void(const std::string&)>& log,const Piece& want){
    auto say=[&](const std::string& row){if(log)log(row);};
#ifndef MUTANT_GEARLOOK_EMPTY_STRIP
    const bool sent=!want.empty();
#else
    const bool sent=true;
#endif
    // 1. The variations (only when the sender said something about this piece): unwanted ones off, wanted ones on.
    if(sent){
        auto have=api.applied?api.applied(t.copy):std::vector<uint64_t>{};
        std::vector<uint64_t> missing;
        for(uint64_t id:want.variations)if(std::find(have.begin(),have.end(),id)==have.end())missing.push_back(id);
        std::vector<uint64_t> resources;bool allHeld=true;
        for(uint64_t id:missing){
            uint64_t r=api.resolve?api.resolve(t,id):0;
            if(!r){
                allHeld=false;
                auto it=st.unresolved.find(id);
                if(it==st.unresolved.end()||now>=it->second){st.unresolved[id]=now+RetryMs;++n_.unresolved;say("variation "+hex(id)+" on piece "+std::to_string(t.index)+" is not held by this game; left out\n");}
            }
            resources.push_back(r);
        }
#ifndef MUTANT_GEARLOOK_REMOVE_UNRESOLVED
        const bool mayRemove=allHeld;
#else
        const bool mayRemove=true;
#endif
        if(mayRemove)for(uint64_t id:have)if(std::find(want.variations.begin(),want.variations.end(),id)==want.variations.end()){
            bool gone=api.remove&&api.remove(t.copy,id);
            say("variation "+hex(id)+" removed from piece "+std::to_string(t.index)+(gone?"":" (component already gone)")+"\n");
            ++n_.removes;
            // A variation change rebuilds the materials: the variables are read back and set again at the next steps.
            return true;
        }
        for(size_t i=0;i<missing.size();++i)if(resources[i]){
            if(now<st.retryAt)return false;
            if(api.add&&api.add(t.copy,resources[i])){++n_.adds;say("variation "+hex(missing[i])+" added to piece "+std::to_string(t.index)+"\n");}
            else{++n_.refused;st.retryAt=now+RetryMs;}
            return true;
        }
    }
    // 2. The shader variables (the pod's copy also gets the BB's light).
    std::vector<Var> wanted=want.vars;
    if(t.pod&&bb_){
        for(auto& v:lightVars(lightOf(tier_))){
            auto it=std::find_if(wanted.begin(),wanted.end(),[&](const Var& o){return o.sameKey(v);});
            if(it!=wanted.end())*it=v;else wanted.push_back(v);
        }
    }
    if(wanted.empty())return false;
    auto live=api.vars?api.vars(t.copy):std::vector<Var>{};
    for(auto& v:wanted){
        auto it=std::find_if(live.begin(),live.end(),[&](const Var& o){return o.sameKey(v);});
        const uint64_t lostKey=uint64_t(v.hash)<<16|v.part;
        if(it!=live.end()&&*it==v){st.lost.erase(lostKey);continue;}
#ifndef MUTANT_GEARLOOK_PART_RANGE
        // The sender's part index is only passed when this copy has that part (gearlook.h partOk): asked before every set,
        // so a copy that changed under us is asked again. A variable for every part needs no part.
        if(v.part!=AllParts&&!(api.part&&api.part(t.copy,v.part))){
            if(st.noPart.insert(lostKey).second){++n_.noPart;
                say("variable "+hex(v.hash)+" part "+std::to_string(v.part)+" left out: the copy of piece "+std::to_string(t.index)+" has no such part (another model than the sender's)\n");}
            continue;}
#endif
#ifndef MUTANT_GEARLOOK_FIGHT_GAME
        if(st.lost[lostKey]>=MostLost)continue;
#endif
        if(now<st.retryAt)return false;
        if(api.setVar&&api.setVar(t.copy,v)){++n_.vars;if(++st.lost[lostKey]==MostLost)say("variable "+hex(v.hash)+" part "+std::to_string(v.part)+" does not stay on piece "+std::to_string(t.index)+": left to the game\n");
            say("variable "+hex(v.hash)+" part "+std::to_string(v.part)+" set on piece "+std::to_string(t.index)+"\n");}
        else{++n_.refused;st.retryAt=now+RetryMs;}
        return true;
    }
    return false;
}
void Dress::step(const std::vector<Target>& targets,const Looks& looks,Api& api,uint64_t now,const std::function<void(const std::string&)>& log){
    if(now<next_)return;
    next_=now+StepMs;
    if(looks.bb){
        if(!bb_||*bb_!=*looks.bb){tier_=tierOf(*looks.bb,tier_);bb_=looks.bb;for(auto& [i,st]:states_)st.done=false;
            if(log)log(std::string("BB ")+(looks.bb->pct==PctUnknown?std::string("?"):std::to_string(looks.bb->pct))+" percent, "+tierName(tier_)+"\n");}
    }else bb_.reset();
    for(auto it=states_.begin();it!=states_.end();){   // a piece that is not a target any more is forgotten
        bool listed=std::any_of(targets.begin(),targets.end(),[&](const Target& t){return t.index==it->first;});
        if(listed)++it;else it=states_.erase(it);
    }
    for(auto& t:targets){
        if(!t.copy)continue;
        Piece want;want.index=t.index;
        for(auto& p:looks.pieces)if(p.index==t.index)want=p;
        const bool light=t.pod&&looks.bb;
        if(want.empty()&&!light)continue;   // nothing sent for it: it keeps what it has
        State& st=states_[t.index];
        if(st.copy!=t.copy){st=State{};st.copy=t.copy;st.changedAt=now;}   // a new copy has nothing applied yet
        if(st.want!=want){st.want=want;st.changedAt=now;st.done=false;st.unresolved.clear();st.lost.clear();st.noPart.clear();}
#ifndef MUTANT_GEARLOOK_SETTLE
        if(now-st.changedAt<SettleMs)continue;
#endif
        if(st.done&&now<st.checkAt)continue;
        if(api.valid&&!api.valid(t.copy))continue;
        bool recheck=st.done;
        if(piece(t,st,api,now,log,want)){
            if(recheck)++n_.again;
#ifndef MUTANT_GEARLOOK_ONE_STEP
            return;
#endif
        }else{st.done=true;st.checkAt=now+RecheckMs;}
    }
}
void Dressers::tick(const std::vector<Wearer>& wearers,Api& api,uint64_t now,const std::function<void(const std::string&)>& log){
#ifndef MUTANT_GEARLOOK_FORGET
    for(auto it=dresses_.begin();it!=dresses_.end();){
        bool listed=std::any_of(wearers.begin(),wearers.end(),[&](const Wearer& w){return w.key==it->first&&!w.targets.empty();});
        if(listed)++it;else it=dresses_.erase(it);
    }
#endif
    for(auto& w:wearers){
        if(!w.looks||w.targets.empty())continue;
        auto key=w.key;
        dresses_[key].step(w.targets,*w.looks,api,now,[&](const std::string& row){if(log)log("GEARLOOK player "+std::to_string(key)+" "+row);});
    }
}
Api nativeApi(discovery::Sampler& s,std::function<std::vector<uint64_t>(const Target&)> sources){
#ifndef _WIN32
    (void)s;(void)sources;throw std::runtime_error("native gear looks API requires Windows");
#else
    // The Xbox build has the same functions (its own bytes below): no stack cookie in the component create, more saved
    // registers in add/set/exists, and exists reads the model part itself instead of calling the lookup.
    static const codepins::Table entries={
        {"apply variation",ApplyVariationCall,{0x48,0x83,0xec,0x28,0x48,0x85,0xc9,0x74,0x19,0x48,0x85,0xd2,0x74,0x14,0x41,0xb0,0x01,0xe8}},
        {"remove component",RemoveComponentCall,{0x4c,0x8b,0xdc,0x56,0x57,0x48,0x83,0xec,0x78,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8b,0x81,0x88,0x00,0x00,0x00},
            {{"xbox",{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x68,0x48,0x8b,0x81,0x88}}}},
        {"shader variable component",SvCreateCall,{0x40,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x48,0x8b,0xf9},
            {{"xbox",{0x40,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf9,0x48,0x8d,0x15,-1,-1,-1,-1,0x48,0x81,0xc1,0x90,0x00,0x00,0x00,0xe8}}}},
        {"shader variable add",SvAddCall,{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1}}}},
        {"shader variable exists",SvExistsCall,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x30,0x49,0x63,0xf8,0x4c,0x8b,0xfa,0x4c,0x8b,0xf1}}}},
        {"shader variable set",SvSetCall,{0x40,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x30,0x48,0x63,0xbc,0x24,0x90,0x00,0x00,0x00}}}}};
    static codepins::Once checked;checked.require(s,entries,"gear looks functions");
    using ApplyFn=void(*)(uint64_t,uint64_t);using RemoveFn=void(*)(uint64_t,uint64_t);using CreateFn=uint64_t(*)(uint64_t);
    using AddFn=void(*)(uint64_t,uint32_t*,float*,int,int);using ExistsFn=uint64_t(*)(uint64_t,uint32_t*,int);
    auto apply=reinterpret_cast<ApplyFn>(s.base+ApplyVariationCall);auto remove=reinterpret_cast<RemoveFn>(s.base+RemoveComponentCall);
    auto create=reinterpret_cast<CreateFn>(s.base+SvCreateCall);auto add=reinterpret_cast<AddFn>(s.base+SvAddCall);
    auto exists=reinterpret_cast<ExistsFn>(s.base+SvExistsCall);auto set=reinterpret_cast<AddFn>(s.base+SvSetCall);
    auto* sp=&s;
    // A copy of ours: a plain entity or a backpack (gear.h), with its own ArtParts data.
    auto ours=[sp](uint64_t e){uint64_t v=0,apd=0;return q(*sp,e,v)&&(v==sp->base+gear::EntityVtable||v==sp->base+gear::BackpackVtable)&&q(*sp,e+EntityApd,apd)&&apd;};
    Api a;
    a.valid=[ours](uint64_t e){return ours(e);};
    a.applied=[sp,ours](uint64_t e){std::vector<uint64_t> ids;if(!ours(e))return ids;for(auto& x:appliedOf(*sp,e))ids.push_back(x.id);std::sort(ids.begin(),ids.end());return ids;};
    a.resolve=[sp,sources](const Target& t,uint64_t id)->uint64_t{auto found=resourcesOf(*sp,sources(t));auto it=found.find(id);return it==found.end()?0:it->second;};
    a.add=[apply,ours](uint64_t e,uint64_t resource){if(!ours(e)||!resource)return false;apply(e,resource);return true;};
    a.remove=[sp,remove,ours](uint64_t e,uint64_t id){if(!ours(e))return false;for(auto& x:appliedOf(*sp,e))if(x.id==id){uint64_t owner=0;if(!q(*sp,x.component+ComponentOwner,owner)||!owner)return false;remove(owner,x.component);return true;}return false;};
    a.vars=[sp,ours](uint64_t e){return ours(e)?liveVars(*sp,e):std::vector<Var>{};};
    a.part=[sp,ours](uint64_t e,uint16_t part){return ours(e)&&partOk(*sp,e,part);};
    a.setVar=[sp,ours,create,add,exists,set](uint64_t e,const Var& v)->bool{
        uint64_t apd=0,sv=0,back=0;
        if(!ours(e)||!varOk(v)||!q(*sp,e+EntityApd,apd)||!isVtable(*sp,apd,ApdVtable))return false;
        // Here too, right before the calls (Dress asks api.part first): 0x22b32e0 indexes the model parts with the part unchecked.
        if(!partOk(*sp,e,v.part))return false;
        if(!q(*sp,apd+ApdSv,sv)||!sv){
            // As the game's own cap colour does: make the component and link it both ways.
            sv=create(e);if(!sv||!isVtable(*sp,sv,SvVtable))return false;
            *reinterpret_cast<uint64_t*>(sv+SvApd)=apd;*reinterpret_cast<uint64_t*>(apd+ApdSv)=sv;
        }
        // The calls index the parts of the ArtPartsData the component points at: the one just checked.
        if(!isVtable(*sp,sv,SvVtable)||!q(*sp,sv+SvApd,back)||back!=apd)return false;
        float values[4]{0,0,0,0};for(unsigned i=0;i<v.count;++i)values[i]=fromHalf(v.half[i]);
        uint32_t hash=v.hash;int32_t n=0;const uint32_t part=gamePart(v.part);
        if(!sp->read(sv+SvCount,&n,4))return false;
        if((exists(sv,&hash,int32_t(part))&0xff)!=0)set(sv,&hash,values,v.count,int32_t(part));
        else if(n<48)add(sv,&hash,values,v.count,int32_t(part));   // the game's own gear has one to eight entries
        else return false;
        return true;};
    return a;
#endif
}
}
