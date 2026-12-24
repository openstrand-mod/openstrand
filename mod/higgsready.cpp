#include "higgsready.h"
#include "codepatch.h"
#include "gamelayout.h"
#include "wrapguard.h"
#include <atomic>
#include <cstring>
#include <stdexcept>
namespace mod::higgsready {
namespace {
std::atomic<uint64_t> mine{0};std::atomic<bool> on{false};
#ifdef _WIN32
using ReadyFn=bool(*)(void*);ReadyFn gameReady=nullptr;
bool wrapReady(void* unit){
    const wrapguard::Scope inside;uint64_t resource=0;std::memcpy(&resource,static_cast<const uint8_t*>(unit)+UnitResource,sizeof resource);
    return ours(resource)||gameReady(unit);}
codepatch::Group patches("higgsready");
#endif
}
void own(uint64_t resource){mine.store(resource,std::memory_order_relaxed);}
bool ours(uint64_t resource){
#ifndef MUTANT_HIGGSREADY_ANY
    return resource&&resource==mine.load(std::memory_order_relaxed);
#else
    return resource;   // the mutant: the game's own Higgs too, who is still being made
#endif
}
bool installed(){return on.load();}
std::string verify(const discovery::Sampler& s){
    uint64_t higgs=0,other=0;uint8_t yes[3]={};
    if(image::unmapped(s.base+HiggsUnitVtable)||image::unmapped(s.base+CatcherUnitVtable))return "no place for the units' tables in this game build";
    if(!s.read(s.base+HiggsUnitVtable+ReadySlot,&higgs,8)||!s.read(s.base+CatcherUnitVtable+ReadySlot,&other,8)||!s.read(other,yes,sizeof yes))return "the units' tables are not readable";
    if(yes[0]!=0xb0||yes[1]!=1||yes[2]!=0xc3)return "the other units do not simply say yes there";   // mov al,1; ret
    if(!higgs||higgs==other)return "Higgs's unit says yes by itself";
    return {};}
#ifdef _WIN32
void install(discovery::Sampler& s){
    if(on.load())return;
    if(const auto why=verify(s);!why.empty())throw std::runtime_error(why);
    uint64_t game=0;const uint64_t at=s.base+HiggsUnitVtable+ReadySlot;if(!s.read(at,&game,8)||!game)throw std::runtime_error("its table is not readable");
    gameReady=reinterpret_cast<ReadyFn>(game);std::string why;
    if(!patches.apply({codepatch::slot("ready",at,reinterpret_cast<uint64_t>(&wrapReady),game)},why))throw std::runtime_error(why);
    on.store(true);}
#else
void install(discovery::Sampler&){throw std::runtime_error("Higgs's answer needs the game");}
#endif
}
