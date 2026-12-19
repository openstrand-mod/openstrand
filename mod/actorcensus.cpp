#include "actorcensus.h"
#include "codepins.h"
#include "image.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
namespace mod::actorcensus {
namespace {
std::string hex(uint64_t n){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(n));return b;}
std::string fix(double v,int d=2){char b[40];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
std::string pad(unsigned n,int w){char b[16];std::snprintf(b,sizeof b,"%0*u",w,n);return b;}
bool q(const discovery::Sampler& s,uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);}
bool guidZero(const std::array<uint8_t,16>& g){for(auto c:g)if(c)return false;return true;}
std::string gridText(bool has,const double (&p)[3]){
    if(!has||!posOk(p))return "?";
    char b[80];std::snprintf(b,sizeof b,"%lld,%lld,%lld",static_cast<long long>(std::llround(p[0])),static_cast<long long>(std::llround(p[1])),static_cast<long long>(std::llround(p[2])));
    return b;
}
std::string guidHex(const std::array<uint8_t,16>& g){
    static const char* d="0123456789ABCDEF";std::string t;for(auto c:g){t+=d[c>>4];t+=d[c&15];}return t;
}
uint64_t ripTarget(const discovery::Sampler& s,uint64_t rva,unsigned dispAt,unsigned len){
    // decoded where the instruction is in the running build (codepins.h target): a mapped build moves the displacement
    const uint64_t t=codepins::target(s,rva,dispAt,len);return image::unmapped(t)?0:t;
}
// A class by its exact vtable: vt[0] is the RTTI getter (`lea rax,rtti; ret`) and the RTTI's name is the class's.
struct Cls {const char* name;uint64_t vt,getter,rtti;};
constexpr Cls Bot={"DSDeliveryBotGameActor",BotVtable,BotGetter,BotRtti},Cart={"DSCartGameActor",CartVtable,CartGetter,CartRtti};
}
// The RTTI getters (`lea rax,[rip+type]; ret`): the same shape in both builds, only the displacement moves.
const codepins::Table& getterPins(){
    static const codepins::Table pins={
#ifndef MUTANT_ACTORCENSUS_GETTER
        {"delivery bot RTTI getter",BotGetter,{0x48,0x8d,0x05,-1,-1,-1,-1,0xc3}},
        {"cart RTTI getter",CartGetter,{0x48,0x8d,0x05,-1,-1,-1,-1,0xc3}}};
#else
        {"delivery bot RTTI getter",BotGetter,{0x48,0x8d,0x05,-1,-1,-1,-1,-1}},   // the mutant: the return is not checked
        {"cart RTTI getter",CartGetter,{0x48,0x8d,0x05,-1,-1,-1,-1,-1}}};
#endif
    return pins;
}
namespace {
bool getterOk(const discovery::Sampler& s,uint64_t getter){
    for(const auto& p:getterPins())if(p.rva==getter)return codepins::differs(s,p).empty();
    return false;
}
bool classOk(const discovery::Sampler& s,const Cls& c){
    uint64_t slot0=0,namePtr=0;
    if(!q(s,s.base+c.vt,slot0)||slot0!=s.base+c.getter||!getterOk(s,c.getter))return false;
    if(ripTarget(s,c.getter,3,7)!=c.rtti||!q(s,s.base+c.rtti+game::RTTI::TypeName,namePtr)||!namePtr)return false;
    char name[48]={};if(!s.read(namePtr,name,sizeof name-1))return false;
    return std::strcmp(name,c.name)==0;
}
}
const char* kindName(Kind k){
    switch(k){case Kind::Bot:return "bot";case Kind::Cart:return "cart";case Kind::Cargo:return "cargo";default:return "enemy";}
}
bool posOk(const double (&p)[3]){for(double v:p)if(!std::isfinite(v)||std::fabs(v)>1e7)return false;return true;}
std::string key(const Item& it){
    if(it.kind==Kind::Cargo){
#ifndef MUTANT_ACTORCENSUS_HELD
        if(it.held)return "c:"+std::to_string(it.code)+":h"+std::to_string(unsigned(it.holderSlot));
#endif
        return "c:"+std::to_string(it.code)+"@"+gridText(it.hasPos,it.pos);
    }
#ifndef MUTANT_ACTORCENSUS_GUIDZERO
    if(it.hasGuid&&!guidZero(it.guid))return "g:"+guidHex(it.guid);
#else
    if(it.hasGuid)return "g:"+guidHex(it.guid);
#endif
    std::string c=it.cls.empty()?"?":it.cls;
    for(char& ch:c)if(ch==' '||ch=='@'||ch=='=')ch='_';
    return "p:"+c+"@"+gridText(it.hasPos,it.pos);
}
uint32_t crc32Update(uint32_t crc,const void* data,size_t n){
    const uint8_t* p=static_cast<const uint8_t*>(data);crc=~crc;
    for(size_t i=0;i<n;++i){crc^=p[i];for(int k=0;k<8;++k)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));}
    return ~crc;
}
uint32_t keysCrc(const std::vector<std::string>& sorted){
    uint32_t c=0;
    for(const auto& k:sorted){c=crc32Update(c,k.data(),k.size());const uint8_t z=0;c=crc32Update(c,&z,1);}
    return c;
}
Summary summarize(const std::vector<Item>& items,Kind kind){
    Summary s;s.kind=kind;
    for(const auto& it:items){
        if(it.kind!=kind)continue;
        ++s.n;
        if(kind!=Kind::Cargo&&it.hasGuid&&!guidZero(it.guid))++s.withGuid;
        if(kind==Kind::Cargo&&it.held)++s.held;
        else if(!it.hasPos||!posOk(it.pos))++s.noPos;
        s.keys.push_back(key(it));
    }
    std::sort(s.keys.begin(),s.keys.end());
#ifndef MUTANT_ACTORCENSUS_DUP
    for(size_t i=1;i<s.keys.size();++i)if(s.keys[i]==s.keys[i-1])++s.duplicates;
#endif
    s.crc=keysCrc(s.keys);
    return s;
}
std::string summaryLine(const std::string& tag,const Summary& s){
    char crc[16];std::snprintf(crc,sizeof crc,"0x%08X",unsigned(s.crc));
    return "ACTORCENSUS summary tag="+tag+" kind="+kindName(s.kind)+" n="+std::to_string(s.n)+" guid="+std::to_string(s.withGuid)+" held="+std::to_string(s.held)+
           " nopos="+std::to_string(s.noPos)+" dup="+std::to_string(s.duplicates)+" crc="+crc;
}
std::optional<Command> parse(const std::string& line){
    std::istringstream in(line);std::string verb;
    if(!(in>>verb)||verb!="actorcensus")return std::nullopt;
    Command c;bool kinds=false,radius=false,tag=false,lines=false;
    for(std::string t;in>>t;){
        if(t=="nolines"&&!lines){lines=true;c.lines=false;continue;}
        const auto eq=t.find('=');if(eq==std::string::npos)return std::nullopt;
        const std::string k=t.substr(0,eq),v=t.substr(eq+1);
        if(k=="kinds"&&!kinds){
            if(v.empty()||v.size()>2||v.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
            const unsigned n=unsigned(std::stoi(v));
#ifndef MUTANT_ACTORCENSUS_KINDS
            if(n<1||n>AllKinds)return std::nullopt;
#endif
            c.kinds=n;kinds=true;
        }else if(k=="radius"&&!radius){
            char* end=nullptr;const double r=std::strtod(v.c_str(),&end);
            if(v.empty()||!end||*end||!std::isfinite(r)||r<0||r>100000)return std::nullopt;
            c.radius=r;radius=true;
        }else if(k=="tag"&&!tag){
            if(v.empty()||v.size()>16||v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)return std::nullopt;
            c.tag=v;tag=true;
        }else return std::nullopt;
    }
    return c;
}
std::string refusal(const World& w){
#ifndef MUTANT_ACTORCENSUS_GATE
    if(!w.lab)return "not a lab build";
    if(!w.thread)return "not on the game thread";
    if(!w.settled)return "the world is not settled (a load, a page or a Game Over covers it)";
#endif
    return {};
}
const codepins::Table& pinTable(Group g){
    static const codepins::Table actors={
        // Xbox: the registry's insert loads the manager global itself (no rcx load before the call), and keys the map
        // by the same crc32 of the locator's +8/+0x10 (it also adds a second key, +0x88).
        {"GameActor spawn: actor +0x18 = the request's locator",0x22f7bbf,{0x48,0x8b,0x53,0x48,0x48,0x89,0x57,0x18,0xc6,0x87,0x8e,0x00,0x00,0x00,0x00,0x48,0x85,0xd2,0x74,0x10,0x44,0x8b,0x47,0x08,0x48,0x8b,0x0d},
            {{"xbox",{0x48,0x8b,0x53,0x48,0x48,0x89,0x57,0x18,0xc6,0x87,0x8e,0x00,0x00,0x00,0x00,0x48,0x85,0xd2,0x74,0x09,0x44,0x8b,0x47,0x08,0xe8,-1,-1,-1,-1}}}},
        {"registry locator map: crc32 of locator +8 / +0x10",0x22fb41f,{0x49,0x81,0xc6,0xc0,0x04,0x00,0x00,0x45,0x33,0xed,0x45,0x8b,0xfd,0xf2,0x4c,0x0f,0x38,0xf1,0x7d,0x08,0x45,0x8b,0xff,0x4d,0x8b,0x1e,0xf2,0x4c,0x0f,0x38,0xf1,0x7d,0x10},
            {{"xbox",{0x4c,0x8d,0x45,0x08,0x33,0xdb,0x8b,0xd3,0x4c,0x8d,0x4c,0x24,0x70,0xf2,0x49,0x0f,0x38,0xf1,0x10,0x8b,0xd2,0x48,0x8d,0x8f,0xc0,0x04,0x00,0x00,0xf2,0x49,0x0f,0x38,0xf1,0x50,0x08}}}},
        {"GameActor transform getter (+0x28)",0x1a87230,{0x48,0x8d,0x41,0x28,0xc3}},
    };
    static const codepins::Table cargo={
        // From the manager global's load on (BaggageArrayCode+6): the Xbox export is a one-jump thunk whose body
        // (its own place, the map's hand site) loads the same global into rdi.
        {"baggage array (+0x20, 0x240 each, +0x21 in use)",BaggageArrayCode+6,{0x48,0x8b,0x1d,0xdb,0x35,0xf2,0x04,0x81,0xe1,0xff,0xff,0x1f,0x00,0x8b,0xc1,0x81,0xf9,0xff,0xff,0x1f,0x00,0x74,0x30,0x25,0xff,0x1f,0x00,0x00,0x48,0x8d,0x04,0xc0,0x48,0xc1,0xe0,0x06,0x80,0x7c,0x18,0x41,0x00,0x74,0x1c,0x48,0x8d,0x53,0x20,0x48,0x03,0xd0},
            {{"xbox",{0x48,0x8b,0x3d,-1,-1,-1,-1,0x81,0xe1,0xff,0xff,0x1f,0x00,0x81,0xf9,0xff,0xff,0x1f,0x00,0x0f,0x84,-1,-1,-1,-1,0x8b,0xc1,0x25,0xff,0x1f,0x00,0x00,0x48,0x8d,0x04,0xc0,0x48,0xc1,0xe0,0x06,0x80,0x7c,0x38,0x41,0x00}}}},
        {"DSBaggage2_GetBaggageCaseType (list item +0x28)",0x2cd1f60,{0x48,0x8b,0x41,0x28,0x0f,0xb6,0x40,0x3b,0xc3}},
        // Xbox: the same reads in other registers.
        {"baggage range query: the place +0x38 / +0x48",0x2ca8f10,{0x49,0x8b,0x37,0xc5,0xf8,0x10,0x56,0x38,0xc5,0xfb,0x10,0x4e,0x48},
            {{"xbox",{0x4c,0x8b,0x2e,0xc4,0xc1,0x7b,0x10,0x45,0x48,0xc4,0xc1,0x78,0x10,0x55,0x38}}}},
        {"place step: +0x80 held, +0x90 holder, kind +1",0x2cd9107,{0x80,0xbb,0x80,0x00,0x00,0x00,0x01,0x75,0x2d,0x40,0x84,0xed,0x74,0x76,0x48,0x8b,0x83,0x90,0x00,0x00,0x00,0x0f,0xb6,0x48,0x01},
            {{"xbox",{0x80,0xbb,0x80,0x00,0x00,0x00,0x01,0x75,0x2a,0x45,0x84,0xf6,0x74,0x69,0x48,0x8b,0x83,0x90,0x00,0x00,0x00,0x0f,0xb6,0x48,0x01}}}},
        {"DSBaggage2_GetMissionId (+0xB0)",0x1fff050,{0x48,0x8b,0x81,0xb0,0x00,0x00,0x00,0xc3}},
        {"baggage array end: the range query's list count +0x44D620",0x2ca898b,{0x49,0x63,0x88,0x20,0xd6,0x44,0x00,0x49,0x8d,0x98,0x30,0xd6,0x44,0x00},
            {{"xbox",{0x49,0x63,0x8d,0x20,0xd6,0x44,0x00,0x49,0x8d,0xb5,0x30,0xd6,0x44,0x00}}}},
    };
    return g==Group::Actors?actors:cargo;
}
std::string pins(const discovery::Sampler& s,Group g){
#ifdef MUTANT_ACTORCENSUS_PINS
    (void)s;(void)g;return {};
#else
    if(auto why=codepins::check(s,pinTable(g));!why.empty())return why;
    if(g==Group::Actors){
        if(!classOk(s,Bot)&&!classOk(s,Cart))return "neither the delivery bot nor the cart class has this build's vtable and name";
        return {};
    }
    // The baggage array's code loads the manager's global (the instruction six bytes in).
    if(ripTarget(s,BaggageArrayCode+6,3,7)!=game::DSBaggage2Manager::Slot)return "the baggage array's code loads another manager global";
    return {};
#endif
}
Census read(const discovery::Sampler& s,unsigned kinds,const World& w){
    Census c;
    auto dist=[&](Item& it){if(w.porterKnown&&it.hasPos)it.dist=std::sqrt(std::pow(it.pos[0]-w.at[0],2)+std::pow(it.pos[1]-w.at[1],2)+std::pow(it.pos[2]-w.at[2],2));};
    const unsigned actorKinds=kinds&(kindBit(Kind::Bot)|kindBit(Kind::Cart)|kindBit(Kind::Enemy));
    if(actorKinds){
        const std::string why=pins(s,Group::Actors);
        uint64_t reg=0;int32_t units=0;
        if(!why.empty())c.whyActors="off ("+why+")";
        else if(!q(s,s.base+game::GameActorManager::Slot,reg)||!reg)c.whyActors="no actor manager (no world?)";
        else if(!s.read(reg+RegistryUnitCount,&units,4)||units<=0||units>int32_t(MaxUnits))c.whyActors="the manager reads "+std::to_string(units)+" units: refused";
        else{
            c.actorsRead=true;
            const bool botOk=classOk(s,Bot),cartOk=classOk(s,Cart);
            uint64_t arr=0;q(s,reg+RegistryUnits,arr);
            struct Family{uint64_t vt;const char* name;};
            static const Family enemies[]={{game::DSMuleGameActorUnit::Vtable,"mule"},{game::DSMuleCPGameActorUnit::Vtable,"mulecamp"},{game::DSGazerGameActorUnit::Vtable,"gazer"},
                {game::DSCatcherJellyfishGameActorUnit::Vtable,"jellyfish"},{game::DSCatcherGameActorUnit::Vtable,"catcher"}};
            std::vector<uint64_t> actors;
            for(int32_t i=0;i<units;++i){
                uint64_t unit=0,list=0,uvt=0;int32_t n=0;
                if(!arr||!q(s,arr+8ull*unsigned(i),unit)||!unit||!s.read(unit+game::GameActorUnit::ActorCount,&n,4)||n<=0||n>int32_t(MaxActorsPerUnit)||
                   !q(s,unit+game::GameActorUnit::Actors,list)||!list)continue;
                actors.assign(size_t(n),0);
                if(!s.read(list,actors.data(),actors.size()*8))continue;
                q(s,unit,uvt);
                const char* enemy=nullptr;
                for(const auto& e:enemies)if(uvt==s.base+e.vt)enemy=e.name;
                for(uint64_t a:actors){
                    if(!a)continue;
                    ++c.walked;
                    uint64_t vt=0;uint8_t head[0x70]={};
                    if(!q(s,a,vt)||!s.read(a,head,sizeof head))continue;
#ifndef MUTANT_ACTORCENSUS_INUSE
                    if(!head[ActorInUse])continue;
#endif
                    Item it;
#ifndef MUTANT_ACTORCENSUS_CLASS
                    if(vt==s.base+BotVtable&&botOk&&(kinds&kindBit(Kind::Bot))){it.kind=Kind::Bot;it.cls=Bot.name;}
                    else if(vt==s.base+CartVtable&&cartOk&&(kinds&kindBit(Kind::Cart))){it.kind=Kind::Cart;it.cls=Cart.name;}
#else
                    if(vt==s.base+BotVtable&&(kinds&kindBit(Kind::Bot))){it.kind=Kind::Bot;it.cls=Bot.name;}
                    else if(vt==s.base+CartVtable&&(kinds&kindBit(Kind::Cart))){it.kind=Kind::Cart;it.cls=Cart.name;}
#endif
                    else if(enemy&&(kinds&kindBit(Kind::Enemy))){it.kind=Kind::Enemy;it.cls=enemy;}
                    else continue;
                    std::memcpy(&it.id,head+ActorId,4);std::memcpy(&it.state,head+ActorState,4);
                    uint64_t loc=0;std::memcpy(&loc,head+ActorLocator,8);
                    if(loc&&s.read(loc+LocatorGuid,it.guid.data(),16)&&!guidZero(it.guid))it.hasGuid=true;
                    else if(!loc)++c.noLocator;
                    double p[3];std::memcpy(p,head+ActorPlace,24);
                    if(posOk(p)){it.hasPos=true;std::memcpy(it.pos,p,24);}
                    dist(it);c.items.push_back(it);
                }
            }
        }
    }
    if(kinds&kindBit(Kind::Cargo)){
        const std::string why=pins(s,Group::Cargo);
        uint64_t mgr=0;
        if(!why.empty())c.whyCargo="off ("+why+")";
        else if(!q(s,s.base+game::DSBaggage2Manager::Slot,mgr)||!mgr)c.whyCargo="no baggage manager (no world?)";
        else{
            c.cargoRead=true;
            constexpr unsigned chunk=256;const uint64_t stride=game::DSBaggage2Manager::RecordStride;
            std::vector<uint8_t> buf(size_t(chunk*stride));
            for(uint64_t base=0;base<BagMax;base+=chunk){
                const unsigned cnt=unsigned(BagMax-base<chunk?BagMax-base:chunk);
                if(!s.read(mgr+game::DSBaggage2Manager::Records+stride*base,buf.data(),size_t(stride*cnt)))continue;
                for(unsigned j=0;j<cnt;++j){
                    const uint8_t* b=buf.data()+stride*j;
#ifndef MUTANT_ACTORCENSUS_CARGOUSE
                    if(!b[game::DSBaggage2::Where])continue;
#endif
                    ++c.inUse;
                    Item it;it.kind=Kind::Cargo;it.index=unsigned(base+j);
                    it.heldRaw=b[game::DSBaggage2::CarrierType];it.held=it.heldRaw==1;
                    uint64_t li=0,holder=0,mission=0;
                    std::memcpy(&li,b+game::DSBaggage2::Item,8);std::memcpy(&holder,b+game::DSBaggage2::CarrierSlot,8);std::memcpy(&mission,b+game::DSBaggage2::Mission,8);
                    it.order=mission!=0;
                    if(li)s.read(li+ListNameCode,&it.code,4);
                    if(holder){s.read(holder,&it.holderKind,1);s.read(holder+1,&it.holderSlot,1);}
                    std::memcpy(it.pos,b+game::DSBaggage2::Position,24);it.hasPos=posOk(it.pos);
                    dist(it);c.items.push_back(it);
                }
            }
        }
    }
    return c;
}
std::vector<std::string> text(const Census& c,const Command& cmd){
    std::vector<std::string> out;unsigned listed=0;unsigned per[KindCount]={};
    const std::string tag=cmd.tag;
    for(const auto& it:c.items){
        const unsigned n=per[unsigned(it.kind)]++;
#ifndef MUTANT_ACTORCENSUS_RADIUS
        if(!cmd.lines||(cmd.radius>0&&!(it.dist>=0&&it.dist<=cmd.radius))||listed>=MaxLines)continue;
#else
        if(!cmd.lines||listed>=MaxLines)continue;
#endif
        std::string t="ACTORCENSUS item tag="+tag+" kind="+kindName(it.kind)+" n="+pad(n,it.kind==Kind::Cargo?4:3)+" key="+key(it);
        if(it.kind==Kind::Cargo)
            t+=" code="+std::to_string(it.code)+" idx="+std::to_string(it.index)+" held="+std::to_string(unsigned(it.heldRaw))+" holder="+std::to_string(unsigned(it.holderKind))+"/"+
               std::to_string(unsigned(it.holderSlot));
        else t+=" cls="+it.cls+" id="+hex(it.id)+" state="+std::to_string(it.state);
        t+=" at="+(it.hasPos?fix(it.pos[0])+","+fix(it.pos[1])+","+fix(it.pos[2]):std::string("?"))+" d="+(it.dist>=0?fix(it.dist,1):std::string("?"));
        if(it.order)t+=" order=1";
        out.push_back(t);++listed;
    }
    for(int k=0;k<KindCount;++k){
        const Kind kk=Kind(k);
        if(!(cmd.kinds&kindBit(kk)))continue;
        const bool read=kk==Kind::Cargo?c.cargoRead:c.actorsRead;
        if(!read){out.push_back("ACTORCENSUS skipped tag="+tag+" kind="+kindName(kk)+" why="+(kk==Kind::Cargo?c.whyCargo:c.whyActors));continue;}
        out.push_back(summaryLine(tag,summarize(c.items,kk)));
    }
    out.push_back("ACTORCENSUS done tag="+tag+" kinds="+std::to_string(cmd.kinds)+" items="+std::to_string(c.items.size())+" listed="+std::to_string(listed)+" walked="+std::to_string(c.walked)+
                  " cargo_in_use="+std::to_string(c.inUse));
    return out;
}
}
