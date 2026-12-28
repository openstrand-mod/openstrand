#include "ruinedcargo.h"
#include "cutstate.h"
#include "codepatch.h"
#include "gamelayout.h"
#include "wrapguard.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::ruinedcargo {
void Mains::set(const std::set<uint64_t>& now){
    unsigned i=0;for(auto m:now)if(m&&i<Max)ids[i++].store(m,std::memory_order_relaxed);
#ifndef MUTANT_RUINED_MAINS_STAY
    for(;i<Max;++i)ids[i].store(0,std::memory_order_relaxed);
#endif
}
bool Mains::has(uint64_t mission) const {
    if(!mission)return false;
    for(auto& m:ids)if(m.load(std::memory_order_relaxed)==mission)return true;
    return false;
}
bool explosive(uint32_t item){return item==ThermonuclearWeapon||item==AntimatterBomb;}
bool outOfWorld(uint32_t reason){return reason==OutOfWorld||reason==OutOfArea;}
bool kept(const Piece& p,uint32_t hit,const Mains& mains){
#ifndef MUTANT_RUINED_VOIDOUT
    if(hit==HitVoidout)return false;            // the crater takes the porter's order with it, as in the game
#endif
#ifndef MUTANT_RUINED_BOMB
    if(explosive(p.item)||explosive(p.name))return false;
#endif
#ifndef MUTANT_RUINED_PERSON
    if(p.caseType==PersonCase)return false;
#endif
#ifndef MUTANT_RUINED_ANY_ORDER
    return mains.has(p.mission);
#else
    return p.mission!=0;
#endif
}
std::vector<Give> Desk::step(bool terminal,const std::vector<cargo::Record>& records,const std::set<uint64_t>& mains,const std::array<double,3>& porter,
                             const std::function<bool(uint64_t)>& others,const std::function<std::optional<Wear>(const cargo::Record&)>& fresh){
    if(!terminal){given_.clear();tries_=0;return {};}
    std::vector<Give> out;
#ifndef MUTANT_RUINED_LOOKS_FOREVER
    if(tries_>=Tries)return out;
#endif
    ++tries_;
    for(auto& r:records){
        if(!r.mission||!mains.count(r.mission)||explosive(r.item)||explosive(r.hash)||r.caseType==PersonCase)continue;
#ifndef MUTANT_RUINED_WHOLE_TOO
        if(r.life[1]>0)continue;
#endif
#ifndef MUTANT_RUINED_FRIENDS_CASE
        if(others&&others(r.slot))continue;
#endif
        if(given_.count(r.slot))continue;
        const auto wear=fresh(r);if(!wear||!(wear->contents>0))continue;
        given_.insert(r.slot);
        Give g;g.index=r.index;g.slot=r.slot;g.name=r.hash;g.amount=r.amount;g.life[0]=wear->box;g.life[1]=wear->contents;
#ifndef MUTANT_RUINED_LEFT_THERE
        g.bring=cargo::location(r)==cargo::InWorld;
#endif
        // Next to him, one beside the other, away from the terminal's own floor in front of him.
        if(g.bring){const double side=double(out.size()%4)-1.5;g.at={porter[0]+side*0.8,porter[1]+1.6+0.8*double(out.size()/4),porter[2]+0.3};}
        out.push_back(g);
    }
    return out;
}
Moment moment(bool inPlay,bool worldKnown,bool terminal,uint64_t gameState){
    Moment m;m.arm=inPlay;(void)gameState;
#ifndef MUTANT_RUINED_DESK_IN_PLAY_ONLY
    m.desk=worldKnown&&terminal
#else
    m.desk=inPlay&&terminal
#endif
#ifndef MUTANT_RUINED_DESK_IN_ROOM
        &&!(gameState&(cutstate::GsPrivateRoom|cutstate::GsStayRoom))
#endif
        ;
    return m;}
std::string ruinedLine(){return "The order goes on: any terminal gives you a new package.";}
std::string newLine(const std::string& name,bool brought){
    if(name.empty())return brought?"A new package lies next to you.":"You have a new package.";
    return brought?"A new package lies next to you: "+name+".":"You have a new package: "+name+".";}

void Told::add(const Event& e) noexcept {
    const uint64_t v=(e.mission&0xffffffffffffull)|(uint64_t(e.unit&0x3f)<<48)|(uint64_t(1)<<62)|(e.destroyed?uint64_t(1)<<63:0);
#ifndef MUTANT_RUINED_TOLD_TWICE
    for(auto& c:cells_)if(((c.load(std::memory_order_relaxed)^v)<<1)==0)return;
#endif
    for(auto& c:cells_){uint64_t none=0;if(c.compare_exchange_strong(none,v,std::memory_order_relaxed))return;}
}
std::vector<Event> Told::take(){
    std::vector<Event> out;
    for(auto& c:cells_)if(const uint64_t v=c.exchange(0,std::memory_order_relaxed))out.push_back({v&0xffffffffffffull,uint8_t((v>>48)&0x3f),(v>>63)!=0});
    return out;
}

// ---- The hooks --------------------------------------------------------------------------------------------------------
codepins::Table pins(){
    return {
        // The destroyed case written into its order: the null check of the record (the 9 bytes the hook does itself), the frame.
        {"order case destroyed",RuinedRva,{0x48,0x85,0xd2,0x0f,0x84,0x88,0x03,0x00,0x00,0x4c,0x8b,0xdc,0x53,0x56,0x41,0x55,0x48,0x81,0xec,0xc0,0x00,0x00,0x00}},
        // A case destroyed outright: the frame, then the damage of FLT_MAX it does first.
        {"case destroyed outright",DestroyRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x50,0xc5,0xfa,0x10,0x05,-1,-1,-1,-1,0x8b,0xfa,0x89,0x54,0x24,0x20}},
    };
}
std::vector<codepins::OnlyPin> xboxPins(){
    return {{"order case destroyed",image::BuildOnly{"xbox",XboxRuinedRva},{0x48,0x85,0xd2,0x0f,0x84,0xbf,0x04,0x00,0x00,0x4c,0x8b,0xdc,0x53,0x55,0x48,0x81,0xec,0xa8,0x00,0x00,0x00}},
            {"break routine's front",image::BuildOnly{"xbox",XboxBreakRva},{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48,0x8b,0xd9,0x8b,0xfa,0x48,0x8b,0x89,0x90,0x00,0x00,0x00}}};
}
std::string verify(const discovery::Sampler& s){
    std::string why;
    if(codepins::buildName(s)=="xbox"){for(const auto& p:xboxPins())if(why.empty())why=codepins::compare(s,p);}
    else {static codepins::Once once;why=once.verify(s,pins());}
    return why.empty()?std::string():"an order's destroyed case: "+why;
}
namespace {
Mains published;Told told;
std::atomic<bool> armedFlag{false},hooked{false};
}
Mains& mains(){return published;}
bool installed(){return hooked.load();}
void arm(bool on){armedFlag.store(on);}
std::vector<Event> drain(){return told.take();}
#ifdef _WIN32
namespace {
codepatch::Group entries("ruinedcargo");
uint64_t ruinedRest=0;bool breakFront=false;   // breakFront: the second hook stands in the break routine's front (Xbox)
uint8_t *destroyBack=nullptr,*ruinedStub=nullptr,*destroyStub=nullptr;
using RuinedFn=void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint32_t);
using DestroyFn=void(*)(uint64_t,uint32_t,uint32_t);
template<class T> T at(uint64_t p){T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
// The game is in the middle of using this record: its memory is there, and so is its item's.
Piece piece(uint64_t record){
    using namespace game;Piece p;
    p.mission=at<uint64_t>(record+DSBaggage2::Mission);p.unit=at<uint8_t>(record+DSBaggage2::Unit);p.name=at<uint32_t>(record+DSBaggage2::Hash);
    if(const uint64_t item=at<uint64_t>(record+DSBaggage2::Item)){p.item=at<uint32_t>(item+DSGameBaggageListItem::NameCode);p.caseType=at<uint8_t>(item+DSGameBaggageListItem::TypeOfCase);}
    return p;
}
void onRuined(uint64_t missions,uint64_t record,uint8_t a,uint8_t b,uint32_t hit){
    wrapguard::Scope scope;
    if(!record)return;                          // the 9 bytes the jump stands in
    if(armedFlag.load(std::memory_order_relaxed)&&at<float>(record+game::DSBaggage2::Life+4)<=0){
        const auto p=piece(record);
        if(kept(p,hit,published)){told.add({p.mission,p.unit,false});return;}}
    reinterpret_cast<RuinedFn>(ruinedRest)(missions,record,a,b,hit);
}
void onDestroy(uint64_t record,uint32_t reason,uint32_t extra){
    wrapguard::Scope scope;
    if(armedFlag.load(std::memory_order_relaxed)&&record&&(!breakFront||outOfWorld(reason))){
        const auto p=piece(record);
        if(kept(p,reason,published)){
            const float none[2]{0,0};            // ruined where it is; the next frame finds it so and says nothing
            if(at<float>(record+game::DSBaggage2::Life+4)>0){std::memcpy(reinterpret_cast<void*>(record+game::DSBaggage2::Life),none,8);told.add({p.mission,p.unit,true});}
            return;}}
    reinterpret_cast<DestroyFn>(destroyBack)(record,reason,extra);
}
bool stub(uint8_t*& s,void* run){
    if(!s)s=codepatch::arena().take(32);
    if(!s)return false;
    const auto j=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(s),reinterpret_cast<uint64_t>(run));
    std::memcpy(s,j.data(),j.size());codepatch::process().flush(s,j.size());return true;}
codepatch::Item entry(const char* name,uint64_t site,uint8_t* to,std::vector<uint8_t> first){
    return codepatch::code(name,site,codepatch::jump(codepatch::Jump::Rel5,site,reinterpret_cast<uint64_t>(to),5),std::move(first));}
}
void install(discovery::Sampler& s){
    if(installed())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    breakFront=codepins::buildName(s)=="xbox";
    const uint64_t ruined=breakFront?s.base.only(image::BuildOnly{"xbox",XboxRuinedRva}):uint64_t(s.base+RuinedRva),destroy=breakFront?s.base.only(image::BuildOnly{"xbox",XboxBreakRva}):uint64_t(s.base+DestroyRva);
    // The first routine goes on behind its null check, the second behind its first instruction (5 bytes, nothing relative).
    ruinedRest=ruined+9;
    const uint8_t first[5]={0x48,0x89,0x5c,0x24,uint8_t(breakFront?0x18:0x08)};
    if(!destroyBack)destroyBack=codepatch::arena().take(32);
    if(!destroyBack||!stub(ruinedStub,reinterpret_cast<void*>(&onRuined))||!stub(destroyStub,reinterpret_cast<void*>(&onDestroy)))throw std::runtime_error("no memory for the hooks of an order's destroyed case");
    std::memcpy(destroyBack,first,5);
    const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(destroyBack)+5,destroy+5);
    std::memcpy(destroyBack+5,back.data(),back.size());codepatch::process().flush(destroyBack,5+back.size());
    std::string why;
    if(!entries.apply({entry("order case destroyed",ruined,ruinedStub,{0x48,0x85,0xd2,0x0f,0x84}),
                       entry("case destroyed outright",destroy,destroyStub,std::vector<uint8_t>(first,first+5))},why))throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){if(!hooked.exchange(false))return;armedFlag=false;entries.restore();}
#else
void install(discovery::Sampler&){throw std::runtime_error("the hooks of an order's destroyed case need the game");}
void uninstall(){hooked=false;armedFlag=false;}
#endif
}
