#pragma once
// One hit through the game's own damage path: an attack context, a DamageInfo and the entity's OnHit, so the damage, the
// stagger, the credit and the death of the receiving boss or catcher all run as for a hit of a player's own weapon. A raw
// life write cannot do that (a catcher written to zero does not die; a boss's handler is skipped).
//
// Ported from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_combat.cpp ApplyCall and BossApply,
// native/mod/bt_catlink.cpp finish); the sequence is theirs, the steps and the memory are behind Ops so a test can run it.
// Static only: nothing here has run in OpenStrand (game_offsets.md, "Stranded Together addresses (batch 1, static)").
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mod::damageapply {
// The pins of the game calls (the Xbox build's own first bytes where its compile differs).
const codepins::Table& pinTable();
// The attacks that finish a catcher (hematic, floors the catcher's life only when it does not reach 0) and what they carry.
constexpr uint16_t FinishAttack=0x168,FinishAttackAlt=0x0e;
constexpr float FinishAmount=100.f;
constexpr unsigned FinishTries=3;
constexpr uint64_t FinishWaitMs=1000;
// Serial prefixes stamped on the attack context (each handler remembers the serials it saw): 0x5B boss, 0x5C MULE hit apply, never a test's 0x5A.
constexpr uint32_t SerialPrefix=0x5b000000u,MuleSerialPrefix=0x5c000000u;
struct Request {
    uint16_t attack=0;
    float amount=0,mult=1,a20=1;
    uint32_t part=0xffffffffu;
    double point[3]={};                    // world, game axes
    float normal[3]={0,0,1},impulse[3]={};
    bool trackArrival=false;          // read back the serial and check for Cliff queue merging
    bool noOwner=false;                    // no owner: a blast's damage does not fall off from its owner's place
    uint32_t serialPrefix=SerialPrefix;    // top byte stamped on ParamSerial (default boss 0x5B; MULE uses 0x5C)
};
// Refused before anything is called: an attack no hit carries, an amount that is no damage.
bool requestOk(const Request&);
enum class Step : uint8_t { Ready, NoContext, NotContext, NoAttack, NoReceiver, Delivered, NoSerial };
const char* text(Step);
struct Result {
    bool delivered=false;
    Step step=Step::Ready;
    bool mayMerge=true; // Cliff combines resource bit 22 hits under one serial. Unknown is unsafe to retry.
    uint32_t serial=0;
};
// The game's calls and memory the apply needs (the native ones check their pins; a test gives fakes).
struct Ops {
    std::function<uint64_t(uint64_t owner,uint16_t attack)> ctxCreate;
    std::function<uint64_t(uint64_t ctx)> ctxParams;
    std::function<uint64_t(uint16_t attack)> attackEntry;       // the attack registry's entry, 0 when none
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<void(void* di,uint64_t ref,float amount,const float* impulse4,float a20,uint32_t part)> damageInfoInit;
    std::function<void(uint64_t receiver,void* di)> onHit;      // receiver->vt[0x10](receiver, di)
    // Called with the serial the context was stamped with, before onHit: a capture wrap that builds a record synchronously from this
    // hit (mulehit.h) recognizes the exact value as an echo. Optional; no-op when unset.
    std::function<void(uint32_t serial)> noteSynthetic;
    std::function<void(void* di)> release;
    uint64_t onHitAddress=0;                                    // what vt[0x10] must be for an entity's receiver
};
// The finishing hits of one catcher: one real hematic hit, again every second while it lives (up to FinishTries), the second and
// third with the alternate attack when the first did nothing. Ported from Stranded Together (bt_catlink.cpp: kFinishAttacks,
// kFinishTries, kFinishWaitMs). Pure: the hit and the life reading are given.
constexpr uint16_t finishAttack(unsigned tries){return tries==0?FinishAttack:tries==1?FinishAttack:FinishAttackAlt;}
class Finisher {
public:
    struct Job {uint64_t entity=0,life=0;unsigned tries=0;uint64_t nextAt=0;std::function<bool()> live;};
    // A catcher to finish: its entity and the address of its life. The first hit is made by the caller (start); this class repeats.
    bool start(uint64_t entity,uint64_t life,uint64_t now,const std::function<bool(uint64_t entity,uint16_t attack)>& hit,const std::function<bool()>& live);
    // A confirmed world change (including leaving for loading/title) drops all cached addresses.
    void world(uint64_t identity);
    // Each tick: a catcher whose life is gone (<= 0.011 of its own units or unreadable) is done; one still living gets the next hit.
    void tick(uint64_t now,const std::function<bool(uint64_t life,float& out)>& readLife,const std::function<bool(uint64_t entity,uint16_t attack)>& hit);
    size_t pending() const {return jobs_.size();}
    uint64_t gaveUp=0,ended=0;
private:
    std::vector<Job> jobs_;
    uint64_t world_=0;
};
// Applies `r` to the entity (receiver = entity+0x38) with `owner` (0: none) as the context's owner and `credit` as the attacker id.
// `serial`: the caller's counter, advanced. Returns how far it got.
Result apply(const Ops&,uint64_t entity,uint64_t owner,uint32_t credit,const Request& r,uint32_t& serial);
// The native Ops (Windows; the pins are checked once per image); throws when this build differs. Elsewhere: throws.
Ops nativeOps(discovery::Sampler&);
// The id the game credits a kill to: this game's own player (image+0x7bfcfc8), 0 when unreadable.
uint32_t creditId(discovery::Sampler&);
}
