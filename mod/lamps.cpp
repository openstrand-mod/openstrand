#include "lamps.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
namespace mod::lamps {
bool operator==(const Lamp& a,const Lamp& b){return a.at==b.at&&a.colour==b.colour&&a.strength==b.strength&&a.reach==b.reach;}
bool sound(const Lamp& l){
    for(double v:l.at)if(!std::isfinite(v)||std::fabs(v)>1e6)return false;
    for(float v:l.colour)if(!(v>=0&&v<=1))return false;
    return l.strength>=0&&l.strength<=1e7f&&l.reach>=.1f&&l.reach<=300;}
std::map<std::string,Lamp> nearest(const std::map<std::string,Lamp>& all,const std::array<double,3>& eye,size_t most){
    if(all.size()<=most)return all;
    std::vector<std::pair<double,const std::string*>> v;for(auto& [id,l]:all)v.push_back({std::hypot(l.at[0]-eye[0],l.at[1]-eye[1],l.at[2]-eye[2]),&id});
    std::nth_element(v.begin(),v.begin()+long(most),v.end(),[](auto& a,auto& b){return a.first<b.first;});
    std::map<std::string,Lamp> m;for(size_t i=0;i<most;++i)m[*v[i].second]=all.at(*v[i].second);
    return m;}
void Set::step(const std::map<std::string,Lamp>& wanted){
    const uint64_t w=api_.world?api_.world():0;
    // Another world: the ones of the last one went with it.
    if(w!=world_){world_=w;lit_.clear();refused_.clear();}
    if(!w)return;
    if(api_.ready&&!wanted.empty()&&!api_.ready())return;
    size_t did=0;
    for(auto i=lit_.begin();i!=lit_.end();){const auto f=wanted.find(i->first);if(f!=wanted.end()&&f->second==i->second.lamp){++i;continue;}
        if(f!=wanted.end()&&sound(f->second)&&api_.move){auto there=i->second.lamp;there.at=f->second.at;there.strength=f->second.strength;if(there==f->second&&api_.move(i->second.node,there)){i->second.lamp=there;++i;continue;}}
        api_.out(i->second.node);i=lit_.erase(i);}
    for(auto& [id,l]:wanted){if(did>=PerStep||lit_.size()>=Most)break;
        if(lit_.count(id)||!sound(l))continue;
        const auto r=refused_.find(id);if(r!=refused_.end()&&r->second==l)continue;
        ++did;if(const uint64_t n=api_.light(l))lit_[id]={n,l};else refused_[id]=l;}}
const codepins::Table& pins(){
    static const codepins::Table t={
        {"allocate by type",Allocate,{0x40,0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0x51,0x04,0x33,0xdb,0x83,0xfa,0x06,0x77}},
        {"light resource",Build,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x02,0x25,0xff,0xff}},
        {"light of a resource",Make,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x41,0x0f,0xb6,0xe8}},
        {"light strength",Strength,{0xc5,0xfa,0x10,0x81,0x78,0x01,0x00,0x00,0xc5,0xf8,0x2e,0xc1,0x7a,0x02,0x74,0x12}},
        {"node leaves the scene",Leave,{0x48,0x85,0xd2,0x74,0x68,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20}},
        {"tell an object",Tell,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x3e,0xc5,0x56,0x03,0x48,0x33,0xc4}},
        {"node place",SetPlace,{0x40,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0x03,0x60,0x15,0x03,0x48,0x33,0xc4}},
        {"let go",Release,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x41,0x18}}};
    return t;}
Api nativeApi(const discovery::Sampler& s){
    if(codepins::buildName(s)=="xbox")throw std::runtime_error("lamps: not looked up in this build");
    static codepins::Once checked;checked.require(s,pins(),"lamps");
    const auto* sp=&s;const uint64_t slot=s.base+World,vtable=s.base+WorldVtable,type=s.base+Resource,allocate=s.base+Allocate,build=s.base+Build,make=s.base+Make,place=s.base+SetPlace,release=s.base+Release,scene=s.base+Scene,leave=s.base+Leave,tell=s.base+Tell,strength=s.base+Strength,kind=s.base+LightType,init=s.base+InitVtable,resource=s.base+ResourceVtable;
    const auto files=gamefile::native(s);auto file=std::make_shared<uint64_t>(0);auto like=std::make_shared<uint64_t>(0);
    // The render world, when it is the one that is known.
    const auto world=[sp,slot,vtable]{uint64_t w=0,v=0;return sp->read(slot,&w,8)&&w&&sp->read(w,&v,8)&&v==vtable?w:0;};
    const auto graph=[sp,scene]{uint64_t v=0;return sp->read(scene,&v,8)?v:0;};
    const auto call=[sp](uint64_t w,uint64_t at,uint64_t node){uint64_t v=0,f=0;if(!sp->read(w,&v,8)||!sp->read(v+at,&f,8)||!f)return false;reinterpret_cast<void(*)(uint64_t,uint64_t)>(f)(w,node+Drawable);return true;};
    Api a;a.world=[world,graph]{const uint64_t w=world();return w?w*31+graph():0;};   // another scene is another world
    a.ready=[sp,files,file,like,resource]{
        std::string why;*like=0;if(!*file){gamefile::Uuid u{};gamefile::parseUuid(LikeUuid,u);*file=files.open(LikePath,u,why);return false;}
        const uint64_t o=files.object(*file,why);uint64_t vt=0,draws=0;if(!o){if(!why.empty()){files.close(*file);*file=0;}return false;}
        if(!sp->read(o,&vt,8)||vt!=resource||!sp->read(o+ResDraws,&draws,8)||!draws)return false;
        *like=o;return true;};
    a.light=[=](const Lamp& l)->uint64_t{
        const uint64_t w=world(),sc=graph(),from=*like;if(!w||!sc||!from||!sound(l))return 0;
        const uint64_t r=reinterpret_cast<uint64_t(*)(uint64_t)>(allocate)(type);if(!r)return 0;
        std::memset(reinterpret_cast<void*>(r),0,ResourceSize);reinterpret_cast<void(*)(uint64_t)>(build)(r);
        const auto put=[r](uint64_t at,float v){std::memcpy(reinterpret_cast<void*>(r+at),&v,4);};
        const auto hold=[](uint64_t o){__atomic_add_fetch(reinterpret_cast<int32_t*>(o+RefCount),1,__ATOMIC_SEQ_CST);};
        for(auto& p:Copied)std::memcpy(reinterpret_cast<void*>(r+p.at),reinterpret_cast<const void*>(from+p.at),p.size);
        const uint64_t draws=*reinterpret_cast<const uint64_t*>(from+ResDraws);hold(draws);*reinterpret_cast<uint64_t*>(r+ResDraws)=draws;hold(r);   // ours, until a light has it
        for(size_t i=0;i<3;++i)put(ResColour+4*i,l.colour[i]);
        put(ResColour+12,1);put(ResStrength,l.strength);put(ResReach,l.reach);put(ResFar,SeenNear);put(ResFar+4,SeenFar);*reinterpret_cast<uint8_t*>(r+ResEnable)=1;
        const uint64_t n=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(make)(r,sc,1);
        if(n){alignas(16) puppet::Transform p;p.position=l.at;p.rotation={1,0,0,0,1,0,0,0,1};hold(n);   // ours, until it goes out
            reinterpret_cast<void(*)(uint64_t,const void*)>(place)(n,&p);
            struct {uint64_t vtable;uint8_t flag;} message{init,0};uint64_t vt=0,self=0;
            if(sp->read(n,&vt,8)&&sp->read(vt,&self,8))reinterpret_cast<void(*)(uint64_t,uint64_t,const void*,uint64_t)>(tell)(reinterpret_cast<uint64_t(*)(uint64_t)>(self)(n),n,&message,kind);
            call(w,AddSlot,n);}
        reinterpret_cast<void(*)(uint64_t)>(release)(r);                                    // the light holds it from here on
        return n;};
    a.move=[=](uint64_t n,const Lamp& l){if(!world())return false;alignas(16) puppet::Transform p;p.position=l.at;p.rotation={1,0,0,0,1,0,0,0,1};reinterpret_cast<void(*)(uint64_t,const void*)>(place)(n,&p);reinterpret_cast<void(*)(uint64_t,float)>(strength)(n,l.strength);return true;};   // as the game does with its own
    a.out=[=](uint64_t n){
        const uint64_t w=world(),sc=graph();uint32_t f=0;if(!w||!sc||!sp->read(n+InPicture,&f,4))return;
        if(f>>26&1)call(w,TakeSlot,n);
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint32_t)>(leave)(sc,n,1);reinterpret_cast<void(*)(uint64_t)>(release)(n);};
    return a;}
}
