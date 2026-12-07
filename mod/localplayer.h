#pragma once
// The local porter, found one way for every feature: player number 0 of the player manager, as the game's own lookup
// 0x23c60b0(manager, 0) finds it (list +0x38/+0x40, the record whose Number +0x88 is 0). The game uses that lookup for
// its local porter (0x283ec30) and every local-only test (BT, catcher and whale damage, perception), so the mod sees the
// porter exactly when the game does.
//
// Not the exported Player_sExportedGetLocalPlayer path (the selection record and the cached pick +0x48): its record at
// image+0x4b1acb8 is constant .data {list 0, local, human, no filter} with no write site in the pinned build, so its
// "slow selection" branch never runs, and the cached pick is a second copy of the same record. Reading the list
// directly needs no fallback. One cap (MaxPlayers), one rule for a bad entry (skipped, like the game never meets one).
//
// Its protections are proved by test_pose_mutants.py (pose_test.cpp's oracles). Reads only. resolve() is a handful of guarded reads; Runtime::localNow() keeps one result per tick, and a caller that
// reads more of the porter checks same() afterwards (a changed pointer means the reads may belong to another object).
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>

namespace mod::localplayer {
constexpr int32_t MaxPlayers=64;
struct Local {
    uint64_t manager=0;      // *(image+PlayerManager::Slot); 0 at the title screen
    uint64_t list=0;         // the manager's player list (PlayerManager::Players)
    uint64_t slot=0;         // where the record pointer was read (list + 8*i)
    uint64_t record=0;       // the Player (a PlayerGame) whose Number is 0
    uint64_t entity=0;       // its DSPlayerEntity (Player::Entity); 0 while it has none
    uint8_t flags[2]{};      // Player +0x78 (local) and +0x79 (not human), as read
    // The entity's components (DSPlayerEntity: cached by OnMsgEntityInit); 0 when the entity is 0 or a read failed.
    uint64_t controller=0,params=0,inventory=0,carrier=0,life=0;
    // "" when the record and its fields were read; else why not: "manager unreadable", "manager null",
    // "player list unreadable", "no player 0", "player unreadable".
    const char* reason="not read";
    bool found() const {return !*reason;}
    bool localHuman() const {return flags[0]&&!flags[1];}   // Player_ExportedIsLocalHuman
};
namespace detail {
inline bool pointerLike(uint64_t p){return p&&p<0x0000800000000000ull;}
template<class T> bool read(const discovery::Sampler& s,uint64_t at,T& out){return s.read(at,&out,sizeof out);}
inline uint64_t component(const discovery::Sampler& s,uint64_t entity,uint64_t offset){
    uint64_t p=0;return entity&&read(s,entity+offset,p)&&pointerLike(p)?p:0;}
}
inline Local resolve(const discovery::Sampler& s){
    using namespace detail;namespace g=mod::game;
    Local l;int32_t count=0;
    if(!read(s,s.base+g::PlayerManager::Slot,l.manager)){l.manager=0;l.reason="manager unreadable";return l;}
    if(!pointerLike(l.manager)){l.manager=0;l.reason="manager null";return l;}
    if(!read(s,l.manager+g::PlayerManager::Count,count)||count<1||count>MaxPlayers
       ||!read(s,l.manager+g::PlayerManager::Players,l.list)||!pointerLike(l.list)){l.list=0;l.reason="player list unreadable";return l;}
    for(int32_t i=0;i<count;++i){
        uint64_t p=0;uint32_t number=1;
        if(!read(s,l.list+8ull*uint32_t(i),p)||!pointerLike(p)||!read(s,p+g::Player::Number,number))continue;
        if(number!=0)continue;
        l.slot=l.list+8ull*uint32_t(i);l.record=p;break;
    }
    if(!l.record){l.reason="no player 0";return l;}
    uint64_t entity=0;
    if(!s.read(l.record+g::Player::Local,l.flags,sizeof l.flags)||!read(s,l.record+g::Player::Entity,entity)){l.reason="player unreadable";return l;}
    l.entity=pointerLike(entity)?entity:0;
    namespace e=g::DSPlayerEntity;
    l.controller=component(s,l.entity,e::Controller);l.params=component(s,l.entity,e::ParamComponent);
    l.inventory=component(s,l.entity,e::InventoryComponent);l.carrier=component(s,l.entity,e::CarrierComponent);
    l.life=component(s,l.entity,e::LifeComponent);
    l.reason="";return l;
}
// The chain read again: the manager, its list, the record at the same slot and the record's entity are unchanged.
inline bool same(const discovery::Sampler& s,const Local& l){
    using namespace detail;namespace g=mod::game;
    uint64_t manager=0,list=0,record=0,entity=0;
    return l.found()&&read(s,s.base+g::PlayerManager::Slot,manager)&&manager==l.manager
        &&read(s,l.manager+g::PlayerManager::Players,list)&&list==l.list&&read(s,l.slot,record)&&record==l.record
        &&read(s,l.record+g::Player::Entity,entity)&&(pointerLike(entity)?entity:0)==l.entity;
}
}
