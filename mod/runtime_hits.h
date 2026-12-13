#pragma once
// The state of the hits on the copies (enemyhit.h, mulehit.h; sync=authority), Runtime::hits: read only by
// mod_runtime_registry.cpp, so a change here recompiles that part alone. The rules are in runtime.h above hitSend.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::HitState {
    mod::enemyhit::Receiver hitRecv;mod::enemyhit::Speaker hitSpeak;mod::enemyhit::Conditions hitConds;
    // hitActors: each tracked member's copy here, rebuilt by tickEnemyAnim; hitSeen: the last life, stamina and condition polled.
    struct HitActor {uint64_t actor=0;bool puppet=false;};
    std::map<uint64_t,HitActor> hitActors;std::map<uint64_t,mod::enemyhit::Seen> hitSeen;std::map<uint64_t,bool> hitWasMine;
    std::map<uint64_t,uint64_t> hitDownAt;std::set<uint64_t> hitUpWarned;std::vector<mod::enemyhit::Applied> hitQueue;std::vector<mod::enemyhit::Ask> labHitQueue;
    // Who may hit and ack (runtime.h above hitFromAuthority).
    mod::enemyhit::Admission hitAdmit;uint64_t hitRefusedLogged=0,authRefused=0,hitScreened=0;
    std::map<uint64_t,std::pair<uint64_t,uint8_t>> hitHold;   // member -> until when, and the Say's rev heard when the hit was sent
    // Native hits (runtime.h above muleWatch). muleLast: the last five records; hitNative: a member whose record was
    // replayed now and the pools it had then (its condition is not said before the game's own update has run: 100 ms or
    // a change).
    bool muleAsked=false,muleTried=false;std::string muleWhy;std::deque<std::string> muleLast;
    // Lab: `mulehit replay off` makes the authority refuse the native record queue and take the D2 DamageInfo path (which the
    // stage needs to prove acceptingly); `on` is the default. Only a lab read changes it; nothing in a run does.
    bool muleReplayOff=false;uint64_t replayOffLogged=0;
    struct NativeAt {uint64_t at=0;float life=0,stamina=0;};
    std::map<uint64_t,NativeAt> hitNative;
    // D2 native DamageInfo hit apply + restrain tie-gauge engine (enemyhit_apply.h).
    mod::enemyhitapply::Engine hitApply;
    bool hitApplyBound=false;
    uint16_t labHitSeq=0;
    mod::enemyhit::FollowPin followPin;std::string followWhy;uint64_t followLogged=0;   // group_enemy_vitals: its writes that did not take, and why it is off
    uint64_t restrainGuardedLogged=0;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
