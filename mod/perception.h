#pragma once
// Enemy perception lab instruments (research/enemy-perception.md has the hypotheses H1-H9 they test). Build 13300582.
// Lab only: every line needs puppet_probe (the lab's command files) and is refused in a release build, where the hooks
// below are not compiled at all. In puppet.cargo, stamped; every answer is one `PERC VERB {json}` line (or
// `PERC refused: WHY`), read by the kit's perception probe.
//
// Reads (perception.cpp; the reloadable feature module answers these too, on its own reader, so a read can be fixed
// with a hot reload):
//   perc mgr                        H1/H9: the AI manager, every AI's job context (AI+0x3988), the per-player records
//                                   and the PlayerManager lists they should follow
//   perc ais [N]                    the N AIs (default 24) nearest the porter: state, the notice filter, place, target
//   perc ai SEL                     one AI: dependency set (AI+0x28/+0x30), threat records, target, its DS notice and
//                                   knowledge object N (AI+0x3ad8): channels with their perceived entries, knowledge
//   perc stims [N]                  the global visual stimulus list (N nodes nearest the porter, default 32)
//   perc body N                     body N of the last targetinfo (0 the porter): its object, GameActorID, flags and
//                                   its visual stimulus component (resident only: the bodies are the resident's)
//   SEL: 0xADDRESS (an AI) | mule K (the Kth nearest AI with the MULE notice filter) | group G M | last M (registry
//   group member M; resident only)
// Reversible writes (perception_hooks.cpp, resident only: what they install must outlive any feature module):
//   perc filter SEL count|block1|swap ID   N+0x560, the per-AI notice filter, set to the mod's: it counts every call by
//                                   kind and reads the player channel at each kind-1 call; block1 rejects kind 1 (the
//                                   player channel's entry [0]); swap ID moves the channel's entry whose stimulus has
//                                   GameActorID ID into [0] first. Every other call goes on to the AI's own filter.
//   perc filter off | perc filter   every filter put back (only where N+0x560 is still the mod's) | the counters
//   perc mute SEL count|noop        the AI's DSMuleNoPerceptionKnowledgeComponent gets a copy of its vtable whose
//                                   update (slot 5, 0x2ae7c30) is a counting thunk: count calls it on, noop drops it
//   perc mute off | perc mute       vtables put back (only where the copy is still in place) | the counts
//   perc stim N [id ID] [secs S]    body N gets a timed visual stimulus (AIManager_sExportedCreateVisualStimulus with a
//                                   copy of the porter's stimulus resource, Duration 1.5 s), made again every second for
//                                   S s (default 30, at most 300), each node's GameActorID written as ID (default 1)
//   perc stim off | perc stim       stop making them (the last expires by itself) | the counts
#include "gamelayout.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::perception {
using Read=std::function<bool(uint64_t,void*,size_t)>;
using Write=std::function<bool(uint64_t,const void*,size_t)>;
// ---- the game's layout (static research, build 13300582) ----
constexpr uint64_t AiManagerSlot=game::AIManagerGame::Slot,AiManagerGameSlot=game::AIManagerGame::SlotAgain,
    PlayerManagerSlot=game::PlayerManager::Slot;
constexpr uint64_t MgrContext=0xca7e8,MgrAiCount=0xc97c8,MgrAiItems=0xc97d0,MgrRecords=0xca858,RecordStride=0x108,MgrStimHead=0x3c398,MgrPool=0x80;
constexpr unsigned Records=8,MaxAis=4096,MaxStims=0x200;
constexpr uint64_t PmList0Count=0x8,PmList0Items=0x10,PmList3Count=game::PlayerManager::Count,PmList3Items=game::PlayerManager::Players,
    PlayerIndex=game::Player::Number,PlayerEntity=game::Player::Entity;
constexpr uint64_t RecPlayer=0x0,RecObject=0x10,RecSeen=0xa8,RecHeard=0xb8,RecIdentified=0xc8,RecKnowersCount=0xe0;
// AI (DSAIIndividual)
constexpr uint64_t AiVtable=game::DSAIIndividual::Vtable,AiDirty=0x20,AiDepsCount=0x28,AiDeps=0x30,AiState=game::DSAIIndividual::State,
    AiOwner=0x118,AiThreats=game::DSAIIndividual::Threats,ThreatStride=game::DSAIIndividual::ThreatStride,AiThreatCount=0x2c50,
    AiThreatList=0x2c60,AiAlert=game::DSAIIndividual::Alert,AiTarget=game::DSAIIndividual::Target,AiContext=0x3988,AiNotice=0x3ad8;
constexpr unsigned ThreatSlots=32;
constexpr uint64_t ThreatObject=game::AIThreat::Object,ThreatState=game::AIThreat::State;
// DSAINoticeAndKnowledge N
constexpr uint64_t NAi=0x28,NChannelCount=0x40,NChannels=0x48,NFilter2=0x558,NFilter=0x560,NStore=0x568,StoreGroupCount=0x28,StoreGroups=0x30;
constexpr uint64_t ChannelId=0x0,ChannelCount=0x8,ChannelItems=0x10,EntrySize=0x40,KnowledgeSize=0x80,KnowledgeKind=0x18,KnowledgeId=0x68,KnowledgeFlags=0x78;
// visual stimulus node (pool 0xd0)
constexpr uint64_t StimResource=0x8,StimSource=0x10,StimPosition=0x48,StimTime=0x60,StimDuration=0x80,StimId=0x88,StimNext=0xc8;
constexpr uint32_t IdMask=0x1fffff,NoId=game::GameActor::NoActor;
// entity, component
constexpr uint64_t EntityFlags=game::Entity::Flags,EntityObject=0x170,EntityActorId=game::Entity::ActorId,EntityPosition=game::Entity::Position,
    EntityComponentCount=game::Entity::ComponentCount,EntityComponents=game::Entity::Components,ComponentOwner=game::EntityComponent::Owner,
    ComponentResource=game::EntityComponent::Resource,ComponentAi=game::AIIndividualComponent::Ai,
    ComponentAiAgain=game::AIIndividualComponent::AiAgain,VisualComponentStim=0x50,ComponentResStim=0x20;
constexpr uint64_t VisualComponentVtable=0x3d19d18,VisualResourceVtable=0x3d4a550,ResourceDuration=0x2c,ResourceSize=0x50;
constexpr uint64_t MuleFilter=0x2aff430,CreateVisualStimulus=0x25633f0;
constexpr std::array<uint8_t,13> CreateBytes{{0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x81,0xec,0xb0,0x00,0x00,0x00}};
// DSMuleNoPerceptionKnowledgeComponent: not an entity component; found one pointer from the AI by its vtable. Its slot 5
// (0x2ae7c30) runs the no-perception knowledge; +0x38 -> X with X+0x58 the MULE actor (vfunc_5's first reads).
constexpr uint64_t NoPercVtable=0x3db84e0,NoPercUpdate=0x2ae7c30,NoPercHolder=0x38,NoPercActor=0x58;
constexpr unsigned NoPercSlot=5,NoPercSlots=8;
constexpr std::array<uint8_t,8> NoPercBytes{{0x4c,0x8b,0xdc,0x55,0x56,0x41,0x56,0x48}};
constexpr float StimDurationS=1.5f;constexpr uint32_t StimEveryMs=1000,StimDefaultSecs=30,StimMaxSecs=300;
constexpr unsigned MaxKinds=16,FilterSlots=8,MuteSlots=8,ShownEntries=8,ShownIds=4;

// ---- lines ----
struct Sel {enum Kind:uint8_t {Address,Mule,Group,Last} kind=Address;uint64_t address=0;uint32_t index=0,group=0,member=0;};
enum class Mode:uint8_t {Off=0,Count=1,Block1=2,Swap=3,Noop=4};
struct Ask {
    enum Verb:uint8_t {Mgr,Ais,Ai,Stims,Body,FilterOn,FilterOff,FilterStat,MuteOn,MuteOff,MuteStat,StimOn,StimOff,StimStat} verb=Mgr;
    Sel sel;Mode mode=Mode::Count;uint32_t n=0,id=1,secs=StimDefaultSecs;
};
std::optional<Ask> parse(const std::string& line,const std::string& stamp);
const char* verbName(Ask::Verb);
const char* modeName(Mode);
bool residentOnly(const Ask&);   // the bodies, the registry and every write: not the feature module's
struct Gate {bool lab=false,release=false,thread=false;};
std::string refusal(const Gate&,const Ask&);   // "" when allowed (reads need no game thread; writes do)
std::string hex(uint64_t);
std::string where(uint64_t value,uint64_t base);   // "image+0x.." inside the image (256 MiB), else hex

// ---- reads (pure: every game read through `Read`) ----
using Vec3=std::array<double,3>;
struct World {uint64_t base=0,porter=0,body=0;std::optional<Vec3> porterAt;};   // porter/body: entities (0 unknown)
struct AiSeen {uint64_t ai=0,vtable=0,n=0,filter=0,entity=0;uint8_t state=0;bool stateKnown=false;std::optional<Vec3> at;double distance=-1;
    bool mule(uint64_t base) const {return base&&filter==base+MuleFilter;}};
// Every AI of the manager's list (at most MaxAis), with what `perc ais` shows; nearest first when places are known.
std::vector<AiSeen> aiList(const Read&,const World&);
// The AI the selector names among aiList (Address, Mule); 0 when none.
uint64_t pick(const std::vector<AiSeen>&,const Sel&,uint64_t base);
std::string mgrJson(const Read&,const World&);
std::string aisJson(const Read&,const World&,unsigned n);
std::string aiJson(const Read&,const World&,uint64_t ai);
std::string stimsJson(const Read&,const World&,unsigned n);
std::string bodyJson(const Read&,const World&,uint64_t entity,unsigned index);
// The entity of an AI: its owner (AI+0x118) when that is the AI component (it holds the AI at +0x50 or +0x80): its
// owner entity (+0x48); 0 otherwise.
uint64_t aiEntity(const Read&,uint64_t ai);
// The entity's visual stimulus component (vtable image+0x3d19d18) in its component list; 0 when none.
uint64_t visualComponent(const Read&,uint64_t base,uint64_t entity);
// The DSMuleNoPerceptionKnowledgeComponent one pointer from the AI (its 0x6000 bytes); 0 when none. `actor`, when
// known, must be what it names (+0x38 -> +0x58).
uint64_t findNoPerception(const Read&,uint64_t base,uint64_t ai,uint64_t actor,uint64_t* holder=nullptr);

// ---- the notice filter (perception_hooks.cpp installs it; the decision is here, game-free) ----
struct FilterSlot {
    std::atomic<uint64_t> n{0},ai{0},original{0},installedAt{0};std::atomic<uint8_t> mode{0};std::atomic<uint32_t> want{1};std::atomic<bool> live{false};
    std::array<std::atomic<uint64_t>,MaxKinds> calls{};std::atomic<uint64_t> rejected{0},swapped{0},swapMissing{0},chanFound{0},chanMissing{0};
    std::array<std::atomic<uint64_t>,4> countHist{};   // the player channel held 1, 2, 3, 4+ entries at a kind-1 call
    std::atomic<uint32_t> maxCount{0};std::array<std::atomic<uint32_t>,ShownIds> lastIds{};
    std::array<std::atomic<uint32_t>,8> idsSeen{};     // distinct GameActorIDs seen in the player channel (+1; 0 empty)
    void reset();
};
enum class Verdict:uint8_t {Original,Reject};
// One call of the filter for kind `kind` on `entry` of N: counted; kind 1 also reads the player channel of N (its count
// and the entries' GameActorIDs) and, by the slot's mode, rejects it (Block1) or swaps the entry with GameActorID `want`
// into [0] (Swap). Original: go on to the AI's own filter (none: accept).
Verdict decide(FilterSlot&,uint8_t kind,uint64_t entry,uint64_t n,const Read&,const Write&);
std::string filterJson(const std::array<FilterSlot,FilterSlots>&,uint64_t base);
using Filters=std::array<FilterSlot,FilterSlots>;
FilterSlot* filterFind(Filters&,uint64_t n);   // the slot of N (live or put back), lock-free
// `ours` (the mod's filter) into N+0x560 of the AI, its own filter kept as the slot's original; again on the same AI
// changes the mode only. "" or why not (no N, N not this AI's, slots full, the write refused).
std::string filterInstall(Filters&,uint64_t ai,Mode,uint32_t want,uint64_t ours,const Read&,const Write&);
// Every live slot's original back, only where N+0x560 is still `ours` and N still the slot's AI's; the counters stay.
unsigned filterRestore(Filters&,uint64_t ours,const Read&,const Write&,unsigned* skipped=nullptr);

// ---- the no-perception mute ----
// A counting thunk: `lock inc qword [counter]; jmp [target]` (count) or `lock inc qword [counter]; ret` (noop); no
// register but the flags changes, so the update's arguments pass untouched. The counter is the qword at +16.
constexpr size_t ThunkSize=32,ThunkCounter=16,ThunkTarget=24;
std::array<uint8_t,ThunkSize> thunk(Mode,uint64_t target);
// The vtable copy: the qword before the vtable, then its NoPercSlots slots, slot NoPercSlot replaced by fn.
std::array<uint64_t,NoPercSlots+1> vtableCopy(const std::array<uint64_t,NoPercSlots+1>& original,uint64_t fn);
struct MuteSlot {uint64_t component=0,ai=0,original=0;uint8_t* copy=nullptr;uint8_t* code=nullptr;Mode mode=Mode::Off;bool live=false;};
using Mutes=std::array<MuteSlot,MuteSlots>;
std::string muteJson(const Mutes&,const Read&,uint64_t base);
// Memory that is never freed (a game thread may still be inside a thunk or read the copied vtable); executable for code.
using Alloc=std::function<uint8_t*(size_t,bool executable)>;
// The AI's no-perception component (findNoPerception) gets a vtable copy whose slot 5 is a thunk(mode) to the game's
// update. Refused unless the component's vtable and its slot 5 are the game's and the update's first bytes are pinned.
std::string muteInstall(Mutes&,uint64_t base,uint64_t ai,uint64_t actor,Mode,const Read&,const Write&,const Alloc&,uint64_t* component=nullptr);
// Each live copy's original vtable back, only where the component still points at the copy.
unsigned muteRestore(Mutes&,const Read&,const Write&,unsigned* skipped=nullptr);

// ---- the body's timed stimulus ----
// The porter's resource copied with a finite Duration (the export refuses -1, the component's "for ever"); nothing when
// it is not a visual stimulus resource.
std::optional<std::array<uint8_t,ResourceSize>> timedResource(const std::array<uint8_t,ResourceSize>& res,uint64_t base,float seconds);
// Nodes of the global list whose source is `object`; those whose GameActorID is not `id` get it (write). Returns how
// many were found; `written` how many were changed.
unsigned markNodes(const Read&,const Write&,uint64_t base,uint64_t object,uint32_t id,unsigned* written=nullptr);
// The resource of the first live stimulus node whose source is `object` (the porter has no visual stimulus component;
// his node is made elsewhere and still carries its AIVisualStimulusResource at +0x8). 0 when none.
uint64_t nodeResource(const Read&,uint64_t base,uint64_t object);
struct StimState {uint64_t entity=0,object=0,resource=0,until=0,next=0;uint32_t id=1,body=0;uint64_t made=0,refused=0,found=0,written=0;bool on=false;std::string why;};
std::string stimJson(const StimState&);
}
