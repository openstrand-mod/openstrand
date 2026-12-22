#pragma once
// The runtime's side of the shared boss copy: the owner's boss frame read each look, the visitor's copy driven by the mirror engine,
// the captured hits handed to the story boss, and the game's own hit path for the owner's applies and a catcher's finish.
// Windows only in effect (the natives throw elsewhere; the glue then does nothing and says why). Static only.
#include "bossmirror.h"
#include "bossmirror_hook.h"
#include "catchercopy.h"
#include "enemyattack.h"
#include "damageapply.h"
#include "fights.h"
#include "storyboss.h"
#include <functional>
#include <array>
#include <map>
#include <optional>
#include <memory>
#include <string>

namespace mod::bossmirror {
struct GlueSettings {bool mirror=true,hits=true,finish=true,scale=true,lethal=false;};
// Pure decision for arming A4 applier-level scaling on the owner's native Cliff/Higgs boss.
struct ScalePlan {
    bool active=false;
    Kind kind=Kind::Cliff;
    uint64_t target=0;                     // Cliff: actor (comp+0x60); Higgs: entity (comp+0x48)
    float factor=1.f;
    unsigned players=0;
};
ScalePlan scalePlanFor(bool scaleEnabled,bool hookInstalled,storyboss::Role role,const storyboss::Local& l,unsigned players,float factor);
// A pending finisher still names the same catcher component, owning entity and actor.
bool catcherStillLive(const discovery::Sampler&,uint64_t entity,uint64_t life,uint64_t vtable,uint32_t actor);
// The native and game-free paths build and deliver the same DamageInfo.
bool deliverTitan(const discovery::Sampler&,const damageapply::Ops&,uint32_t& serial,
    const storyboss::Part&,uint64_t porter,float amount,bool percent,const std::function<void(const std::string&)>& log);
// Game thread owns the requests. The detours only acknowledge their serials under the hook lock.
class HumanHits {
public:
    enum class Use { Owner, Copy, Defeat };
    struct Hit {
        storyboss::Part part;
        damageapply::Request request;
        Use use;
        bool finish=false;
    };
    using Log=std::function<void(const std::string&)>;
    bool send(const damageapply::Ops&,uint32_t credit,uint32_t& serial,Hit,uint64_t now,const Log&,bool retry=false);
    void tick(const damageapply::Ops&,uint32_t credit,uint32_t& serial,const storyboss::Part* current,Use,
              uint64_t now,const Log&,mod::ImageBase base={},float guardedLife=-1);
    void clear();
    bool pending() const {return !pending_.empty();}
private:
    struct Pending { Hit hit; uint32_t serial; uint64_t due; bool retry,merge,immune; };
    std::vector<Pending> pending_;
};
class Glue {
public:
    Glue(discovery::Sampler&,GlueSettings,std::function<void(const std::string&)> log);
    ~Glue();
    // The pieces of the story boss API this adds (empty when the game's calls differ).
    std::function<bool(const storyboss::Part&,const storyboss::Hit&,const std::array<double,3>&)> applyHit();
    std::function<bool(const storyboss::Part&)> finishPart();
    std::function<bool(const bts::Catcher&)> finishCatcher();
    // Each story boss look: fills the owner's frame in `l`, drives a visitor's copy, takes captured hits. cutscene: a cutscene plays.
    void tick(storyboss::Local& l,storyboss::StoryBoss&,uint64_t now,bool cutscene);
    // Syncs A4 applier-level damage scaling with the current StoryBoss ownership and fresh-visitor count (called before and after StoryBoss::tick).
    void syncScale(const storyboss::Local& l,const storyboss::StoryBoss&,uint64_t now);
    // Every look: repeats the finishing hits of catchers still living, and the real defeat of a visitor's copy.
    void finishTick(uint64_t now);
    // Lab: one hit on `entity` through the game's own path (the copy's applier then sees it like a weapon's hit).
    bool strike(uint64_t entity,uint16_t attack,float amount){return hit(entity,attack,amount);}
    bool strikeHuman(const storyboss::Part&,float amount,bool finish);
    const Engine* engine() const {return engine_.get();}
    bool titanStrike(const storyboss::Part&,uint64_t porter,float amount,bool percent);
    void arenaTick(storyboss::Local&,const storyboss::StoryBoss&,uint64_t now);
    static bool stopArena();
    bool ready() const {return ready_;}
private:
    bool hit(uint64_t entity,uint16_t attack,float amount);
    bool finishNow(const storyboss::Part&);
    bool startFinish(uint64_t entity,uint64_t life);
    bool finishWorld();
    uint64_t entityOfCatcher(uint64_t lifeAddress) const;
    discovery::Sampler& s_;GlueSettings settings_;std::function<void(const std::string&)> log_;
    damageapply::Ops ops_;bool ready_=false;uint32_t serial_=0;
    HumanHits humanHits_;
    uint64_t hitOwner_=0;uint32_t hitFight_=0;
    damageapply::Finisher finisher_;
    uint64_t finishWorld_=0;
    std::unique_ptr<Engine> engine_;Kind engineKind_=Kind::Cliff;uint64_t engineActor_=0,engineEntity_=0;
    struct Defeat {Kind kind=Kind::Cliff;uint64_t actor=0,entity=0,nextAt=0;unsigned tries=0;bool on=false;} defeat_;
    bool hookTried_=false,arenaTried_=false,titanTried_=false;
    uint64_t arenaLogAt_=0;
    uint32_t lastRequest_=0;
    bool beatenHere_=false;   // this game's AfterBeatBoss (the copy's defeat ran)
    bool finishNoHookTold_=false;
    ScalePlan scaleLast_;
    // The story catcher's copy in a visitor's game (catchercopy.h): this game's catcher entity it follows with, and the calls.
    void catcherTick(storyboss::Local& l,storyboss::StoryBoss& sb,uint64_t now,bool ownerDefeated);
    catchercopy::Ops catcherOps(uint64_t entity,uint64_t actor,uint64_t life,uint64_t titanDamage=0);
    // The story boss's own entity when it is one catcher-like boss a copy can follow: the story catcher and the whale (their
    // catcher base component's owner), the titan (its damage component's owner); 0 otherwise.
    uint64_t storyCopyEntity(const storyboss::Local&) const;
    static const storyboss::Part* storyCopyPart(const storyboss::Local&);
    std::unique_ptr<catchercopy::Copy> copy_;uint64_t copyEntity_=0,copyActor_=0;
    bool copyCallsTried_=false;std::string copyCallsWhy_;
    std::function<void(uint64_t)> aiSleep_,aiWake_;
    bool copyCalls();   // the AI's sleep and wake calls, looked up once (false: unavailable, said once)
    // A BT-area fight's copies in a visitor's game (fights.h, one catcher entity): one per catcher of the shown copy, by its record id.
    struct FightCopy {uint64_t entity=0,actor=0;std::unique_ptr<catchercopy::Copy> copy;};
    std::map<uint32_t,FightCopy> fightCopies_;std::string fightCopyWhy_;
public:
    // The catcher's skeleton in every game (catchercopy::poseKey): the entities whose pose this game says (the owner's
    // catchers, by their catcher key) and the asleep copies that show the owner's (by the owner's catcher key). Set by the
    // last fightPlaces / fightCopies / tick; the caller takes only those of the role it has. A copy's actor proves its entity
    // when its pose handlers are given back (posehook::alive): one unknown is never wrapped.
    struct PoseLink {uint64_t catcherKey=0,entity=0,actor=0;};
    const std::vector<PoseLink>& fightPoseMine() const {return fightPoseMine_;}
    const std::vector<PoseLink>& fightPoseCopies() const {return fightPoseCopies_;}
    uint64_t storyPoseMine() const {return storyPoseMine_;}     // the story catcher's entity while this game owns it (0 none)
    uint64_t storyPoseCopy() const {return storyPoseCopy_;}     // this game's story catcher while it is the owner's asleep copy (0 none)
    uint64_t storyPoseCopyActor() const {return storyPoseCopy_?storyPoseActor_:0;}
    // The owner's catchers attacking (enemyattack.h): their animation records read every tick (an attack's pulses last a
    // frame), the BT-area fight's and the story catcher's apart; locked through each attack and its tail.
    // The owner's catcher entities, and this game's Sam (the game's axes; none: not in play).
    void attackTick(uint64_t now,const std::vector<uint64_t>& fightMine,const std::optional<std::array<double,3>>& sam);
    // The story boss this game runs (its owner's look): its bodies' entities and the kind (attackTick watches them); none
    // when this game does not own it.
    void storyBodies(bool owner,uint8_t kind,const std::vector<storyboss::Part>& parts);
    bool fightAttacking(uint64_t now) const {return fightLock_.locked(now);}
    bool storyAttacking(uint64_t now) const {return storyLock_.locked(now);}
private:
    struct AttackWatch {uint64_t manager=0,slots=0,triedAt=0;uint32_t records=0;std::vector<size_t> at;enemyattack::Engage engage;enemyattack::Set set=enemyattack::Set::BtCatcher;bool close=true;std::vector<std::string> atNames;};   // close: the distance and charge count (not a giant's body)
    std::vector<uint64_t> storyBodies_;uint8_t storyKind_=0;
    std::string attackBy_;   // the record the last attack was seen by (the log's "by")
    std::map<uint64_t,AttackWatch> attackWatch_;std::vector<uint8_t> attackRecords_;
    enemyattack::Lock fightLock_,storyLock_;bool fightLocked_=false,storyLocked_=false;
    struct AttackReads {uint64_t reads=0,moved=0,unreadable=0,seen=0,engaged=0;} attackReads_;
    bool attackingNow(uint64_t entity,uint64_t now,const std::optional<std::array<double,3>>& sam,enemyattack::Set set,bool close);
    bool recordsAttack(AttackWatch&,uint64_t entity,uint64_t now);
    std::vector<PoseLink> fightPoseMine_,fightPoseCopies_;uint64_t storyPoseMine_=0,storyPoseCopy_=0,storyPoseActor_=0;
public:
    // BT-area fights (fights.h, one catcher entity). The owner: its catchers' places (the core's axes). A visitor: each look,
    // this game's catchers of the shown copy follow the owner's (`follow` null: none, and what was put to sleep is woken).
    std::vector<fights::Place> fightPlaces(const std::vector<bts::Catcher>&);
    void fightCopies(const std::vector<bts::Catcher>& mine,const fights::OwnerPlaces* follow,uint64_t now);
    void fightUnfollow(const char* why);
    size_t fightCopiesAsleep() const {size_t n=0;for(auto& [id,c]:fightCopies_)n+=c.copy&&c.copy->asleep();return n;}
    const catchercopy::Copy* catcherCopy() const {return copy_.get();}
    uint64_t catcherEntity(uint64_t lifeAddress) const {return entityOfCatcher(lifeAddress);}   // the entity of a catcher's life (0 none)
    uint64_t giantEntity(const storyboss::Local& l) const {return storyCopyEntity(l);}   // lab: the story catcher's or whale's own body (0 none)
};
}
