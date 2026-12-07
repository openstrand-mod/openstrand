#pragma once
// Lab tooling for "enemies that target other players' Sams" (research/multi-sam-targeting.md). Not a feature.
//
//   targetinfo [N] STAMP     read-only: the porter (body 0) and the N nearest other-player bodies (the partner's body,
//                            the others' bodies, the lab crowd), then the AI of the nearest registry groups of walking
//                            kinds. One line each; every field `unreadable` when its read failed.
//   aitarget GROUP BODY STAMP   EXPERIMENTAL, lab only: the game's AlertForEntity "with perfect threat info"
//                            (0x34d5a80(component, entity)) for every member of spawn-registry group GROUP on body BODY
//                            of the last targetinfo (body 0 = the porter: the control, what aware=alert does).
//                            GROUP `last`: the newest live registry group (the one a `spawn` just before made; its key
//                            grows over a game session, so a fixed key in a script names a group long gone).
//
// What the AI side was read from (static, build 13300582; research/multi-sam-targeting.md has the chain):
//   entity +0x88 flags (bit 7 of the low byte: dead, tested by AlertForEntity on the AI's owner), +0xc8 position,
//   +0x170 the object the AI names an entity by (AlertForEntity, the target setter and the stimuli all take it),
//   +0x178 the AIFaction (hostile towards faction G when byte faction+0x6c+G.index(+0x28) is set:
//   AIFaction_ExportedIsHostileTowards 0x2562f10), +0x330 the player controller (+0x20 bias; a catcher's hold needs a
//   DSPlayerController there, 0x26eb610).
//   The AI (component +0x50): its knowledge block K at +0x180 (K+0 its own object). The threats: 32 records of 0xf0
//   at AI +0xe50 (K+0xcd0; record +0 the object, +0xc4 bit 0x2 in use, +0xc5 bit 0x20 perfect info, +0xc state,
//   +0x58 position). The alert level +0x2d70, the wanted level +0x2d74 (an alert sets 3), +0x2d78 who raised it, the
//   current target +0x2dd0 (K+0x2c50, written by 0x2550750, the HTN task SelectTarget's call).
//   A record is only made when the AI's faction is hostile to the object's (0x2518030): the line says so.
#include "gamelayout.h"
#include "discovery.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::multitarget {
constexpr uint64_t EntityFlags=game::Entity::Flags,EntityPosition=game::Entity::Position,EntityAiObject=0x170,EntityFaction=game::Entity::Faction,EntityController=0x330;
constexpr uint64_t ControllerBias=game::WeakPtrRTTITarget::Bias,AiObjectBack=0x8;
constexpr uint8_t DeadBit=0x80;
constexpr uint64_t ComponentCount=game::Entity::ComponentCount,ComponentArray=game::Entity::Components,ComponentOwner=game::EntityComponent::Owner,ComponentAi=game::AIIndividualComponent::Ai,ComponentAiAgain=game::AIIndividualComponent::AiAgain;
constexpr uint64_t DsComponentVtable=game::DSAIIndividualComponent::Vtable,BaseComponentVtable=game::AIIndividualComponent::Vtable,AiVtable=game::DSAIIndividual::Vtable;
constexpr uint64_t FactionIndex=0x28,FactionHostile=0x6c;
constexpr uint64_t AiKnowledge=0x180,AiThreats=game::DSAIIndividual::Threats,ThreatSize=game::DSAIIndividual::ThreatStride,ThreatState=game::AIThreat::State,ThreatFlags=0xc4,ThreatPosition=0x58;
constexpr uint8_t ThreatInUse=0x2,ThreatPerfect=0x20;   // bits of +0xc4 and +0xc5
constexpr uint64_t AiAlert=game::DSAIIndividual::Alert,AiWanted=0x2d74,AiAlertBy=0x2d78,AiTarget=game::DSAIIndividual::Target;
constexpr uint32_t ThreatCount=32,MaxComponents=64,FactionSlots=16,MaxBodies=12,MaxGroups=4,MaxMembers=8,MaxName=64;
constexpr uint32_t DefaultBodies=4;
constexpr uint64_t ImageSpan=0x10000000;
using Vec3=std::array<double,3>;

// The class name of an object by its vtable, as the game's reflection gives it: slot 0 is `lea rax,[rip+desc]; ret`
// and the name pointer is at desc+0x40. Everything read with guarded reads, the code and descriptor inside the image.
std::optional<std::string> className(const discovery::Sampler&,uint64_t base,uint64_t vtable);

struct Component {uint64_t address=0,vtable=0;std::string name;};
// One body: an entity the AI could be told about.
struct Target {
    std::string label;uint64_t entity=0;
    std::optional<uint64_t> vtable,aiObject,aiObjectVtable,aiObjectBack,faction,controller,controllerVtable;
    std::optional<std::string> name,aiObjectName,controllerName;
    std::optional<int32_t> factionIndex;std::optional<std::array<uint8_t,FactionSlots>> hostile;
    std::optional<uint8_t> flags;std::optional<Vec3> position;
    std::optional<std::array<uint64_t,6>> raw;            // +0x160..+0x188, to compare bodies live
    std::optional<std::vector<Component>> components;
    bool has(const char* cls) const;                      // a component of that class
};
Target readTarget(const discovery::Sampler&,uint64_t base,uint64_t entity,const std::string& label);
std::string describe(const Target&,uint64_t base,const Vec3& porter);

// One AI-driven member.
struct Threat {uint32_t slot=0;uint64_t object=0;uint32_t state=0;uint8_t flags=0,more=0;Vec3 position{};};
struct Mind {
    uint64_t entity=0;
    std::optional<uint64_t> component,componentVtable,owner,ai,aiAgain,aiVtable,aiObject,faction,alertBy,target;
    std::optional<uint8_t> ownerFlags;std::optional<int32_t> alert,wanted,factionIndex;
    std::optional<std::array<uint8_t,FactionSlots>> hostile;
    std::optional<std::vector<Threat>> threats;            // the records in use
    bool agree() const {return ai&&aiAgain&&*ai&&*ai==*aiAgain;}
};
Mind readMind(const discovery::Sampler&,uint64_t base,uint64_t entity);
// An actor's entity: *(actor+0x68) less 0x20, or 0.
uint64_t actorEntity(const discovery::Sampler&,uint64_t actor);
// The names of the bodies for a mind line: an object that is the +0x170 object of body i reads "body i".
std::string describe(const Mind&,uint64_t base,const std::vector<Target>& bodies);
// Whether the member's faction is hostile to the body's ("yes", "no", "unreadable"): without it the game makes no
// threat record for the body (0x2518030), whatever AlertForEntity is told.
std::string hostile(const Mind&,const Target&);

// ---- aitarget ------------------------------------------------------------------------------------------------------
struct Gate {bool lab=false,thread=false;};
std::string refusal(const Gate&);   // "" when allowed
// Why the body cannot be named to an AI, or "": it is one of the current bodies, and it has a +0x170 object with a
// vtable in the image.
std::string refusal(const discovery::Sampler&,uint64_t base,const Target&,const std::vector<uint64_t>& current);
// Why this member cannot be alerted, or "": its AI component is an AIIndividualComponent (or the DS one), owned by
// the member's entity, not dead, both AI links agree, the AI is a DSAIIndividual.
std::string refusal(const Mind&,uint64_t base);
using Alert=std::function<void(uint64_t component,uint64_t entity)>;
struct Outcome {unsigned called=0,refused=0;};
// Each member read again (the same component and AI as `planned`) and checked, then alert(component, body entity);
// every member's result logged ("AITARGET ... called" or "refused: why"), with its mind after the call.
Outcome alertAll(const discovery::Sampler&,uint64_t base,const Gate&,const std::vector<Mind>& planned,const Target& body,
                 const std::vector<uint64_t>& current,const std::vector<Target>& bodies,const Alert&,const std::function<void(const std::string&)>& log);

// ---- commands ------------------------------------------------------------------------------------------------------
std::optional<uint32_t> parseInfo(const std::string& line,const std::string& stamp);   // "targetinfo [N] STAMP"
struct Ask {uint32_t group=0,body=0;bool last=false;};
std::optional<Ask> parseTarget(const std::string& line,const std::string& stamp);      // "aitarget GROUP|last BODY STAMP"
// The newest (highest key) group `alive` accepts, 0 when none: `aitarget last`, `watch group last`.
template<class Groups,class Alive> uint32_t newestLive(const Groups& groups,Alive alive){
    uint32_t key=0;
    for(const auto& [k,g]:groups)if(alive(g)){
#ifndef MUTANT_MULTITARGET_LAST
        key=std::max<uint32_t>(key,k);
#else
        if(!key)key=k;
#endif
    }
    return key;}
}
