#include "pickuptarget.h"
#include "image.h"
namespace mod::pickuptarget {
namespace {bool pointerLike(uint64_t p){return p>=0x10000&&p<0x800000000000ull&&!(p&7);}}
int32_t indexOf(uint64_t rec,uint64_t manager){
    const uint64_t first=manager+game::DSBaggage2Manager::Records;
    if(!rec||rec<first)return -1;
    const uint64_t off=rec-first;
#ifndef MUTANT_PICKUPTARGET_UNALIGNED
    if(off%game::DSBaggage2Manager::RecordStride)return -1;
#endif
    if(off/game::DSBaggage2Manager::RecordStride>=game::DSBaggage2Manager::RecordCount)return -1;
    return int32_t(off/game::DSBaggage2Manager::RecordStride);
}
std::optional<Target> read(const discovery::Sampler& s,mod::ImageBase base,uint64_t porter,uint64_t manager,std::string& why){
    if(!porter||!manager){why="no porter entity or cargo manager";return std::nullopt;}
    uint64_t C=0,P=0,H=0,vt=0,rec=0;
    if(!s.read(porter+game::DSPlayerEntity::Controller,&C,8)||!pointerLike(C)){why="the porter's controller is not readable";return std::nullopt;}
    if(!s.read(C,&vt,8)||vt!=base+game::DSPlayerController::Vtable){why="the controller's vtable is not the player controller's";return std::nullopt;}
    if(!s.read(C+game::DSPlayerController::State,&P,8)||!pointerLike(P)){why="the player state is not readable";return std::nullopt;}
    if(!s.read(P,&vt,8)||vt!=base+game::DSPlayerState::Vtable){why="the player state's vtable is not DSPlayerState's";return std::nullopt;}
    if(!s.read(P+StateHandler,&H,8)||!pointerLike(H)){why="the pick-up handler is not readable";return std::nullopt;}
#ifndef MUTANT_PICKUPTARGET_ANY_HANDLER
    if(!s.read(H,&vt,8)||vt!=base+HandlerVtable){why="the pick-up handler's vtable is not 0x3d81e58";return std::nullopt;}
#endif
    if(!s.read(H+HandlerCandidate,&rec,8)){why="the pick-up candidate is not readable";return std::nullopt;}
    Target t;t.candidate=indexOf(rec,manager);
    return t;
}
}
