#pragma once
// How the gear on other players' bodies looks (config key `others_gearlooks`, with `others_gear`; the apply key
// `others_gearlooks_apply`; game_offsets.md, "Gear looks and the BB pod tint"). The gear copies (gear.h) are made from the
// receiver's own pieces, so a player's gold backpack, rain-cover level, shield or case colours and the pod's light would
// show the receiver's own state. Each game reads, for every piece of gear its porter shows,
//   - the ArtPartsVariation components that are applied (the game's texture-set swaps), as the 64-bit id of the variation
//     resource's GUID, and
//   - the live entries of the piece's ArtPartsShaderVariableComponent (colour indices, levels, lights): hash, part, up to
//     four values (as half floats),
// and the BB's stress level and pod state. A receiver finds each variation resource among the resources its own game
// already holds for the matching piece (its own piece, its copy, its porter; nothing is loaded), makes the copy's
// variations equal to the wanted ones (the game's own add and remove calls), then sets each shader variable. The BB's
// stress level becomes a tier (calm, uneasy, stressed, not working) and the tier the light the pod's copy gets.
// The design, the addresses and the rules (what is read, how it is resolved and applied, the BB tiers and their light)
// are from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/gear_look.cpp, bb_state.cpp, bb_rules.hpp,
// docs/real-partner-body.md section 13); the addresses were checked in the RE atlas, game_offsets.md has each verdict.
//
// Wire (no new state kind): marked events of the gear state's type (7) in front of the gear set, after the looks event
// (looks.h; the `ref` high word is the mark: 1 looks, 2 held items, 3 variation, 4 shader variable, 5 BB, 6 to 8 the backpack under
// its load: packlook.h). A piece is named
// by its index in the gear set that follows in the same blob. A variation: item = the low 32 bits of the id; payload =
// piece (5 bits), the high 32 bits. A shader variable: item = the hash; payload = piece (5), count (3), part (9), four
// half floats. The BB: pct (8), flags (8). The payload bits are carried in the ref's low word and three 22-bit centimetre
// fields and the yaw of the event (gearlook.cpp Bits). An older receiver ignores a blob it cannot read whole; a newer one
// reads a blob without these events as "nothing sent".
// Everything here is game-free except nativeApi (Windows).
#include "discovery.h"
#include "gamelayout.h"
#include "gear.h"
#include "packlook.h"
#include "../core/core.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::gearlook {
constexpr uint8_t WireType=7;                 // gear::GearWireType (static_assert in gearlook.cpp)
constexpr uint64_t MarkVariation=3ull<<32,MarkVar=4ull<<32,MarkBb=5ull<<32,MarkPack=7ull<<32,MarkPackTurn=8ull<<32,MarkPackPlace=9ull<<32;   // 6 is the character (charwire.h)
// The backpack: one event with the parts drawn, eight with three joints' rotations each (11 bits a component, the largest left out), two
// with two joints' places each (0.1 mm). The frame goes whole or not at all.
constexpr unsigned PackFrameEvents=10;
// Game layout (build 13300582; from Stranded Together, verified in the RE atlas). Entity: components +90 (count) / +98 (array),
// ArtPartsData +180 (owner +48, shader variables +f0); the variation component (vtable 3cf4850): resource +30, owner +48, applied
// +50; its resource (vtable 3cf4798) has the GUID at +8; the shader variable component (vtable 3cf4bc0): ArtPartsData +80,
// count +50, entries +58, each 0x28 bytes {u64 key (low word hash, high word kind<<27 | part<<18 | sub), u32 hash, f32 v[4],
// u8 count, pad, pad, pad, u8 removed}.
constexpr uint64_t ApdVtable=0x3cf2b18,VariationVtable=0x3cf4850,VariationResourceVtable=0x3cf4798,SvVtable=0x3cf4bc0,PodVtable=0x3da3700;
constexpr uint64_t EntityApd=0x180,ApdOwner=0x48,ApdSv=0xf0,SvApd=0x80,SvCount=0x50,SvEntries=0x58,SvEntrySize=0x28,
    SvEntryValues=0x0c,ComponentResource=0x30,ComponentOwner=0x48,VariationApplied=0x50,ResourceGuid=0x08;
constexpr unsigned MaxLiveEntries=128;
// Game calls (RVAs): the add and remove calls are looks.h's; the shader variable component and its three functions.
// RemoveComponentCall is the entity's remove (entity, component): the one-line wrapper 0x235b910 (component) that passed the
// component's owner (+48) is inlined in the Xbox build, so the mod passes the owner itself, as the wrapper did.
constexpr uint64_t ApplyVariationCall=0x22bc100,RemoveComponentCall=0x235b930,SvCreateCall=0x22b03c0,SvAddCall=0x22bd420,
    SvExistsCall=0x22bd8c0,SvSetCall=0x22bdcc0;
// The porter's BB (RE atlas: 0x2716f60 reads stress +4334 and max +fb0 of the parameter component the porter holds at +54c0):
// parameter component vtable 3d7cb10; the inventory (+54c8) has a reference to the pod at +4d48
// (the game's entity reference: the entity's address + 0x20, the same in 28 live readings) and, by the partner's reading, the
// pod's "blacked out" bit at +4c81 mask 8 (not seen in the executable: unverified).
constexpr uint64_t PorterParams=0x54c0,PorterInventory=0x54c8,ParamsVtable=game::DSPlayerParamComponent::Vtable,ParamStress=0x4334,ParamMax=0xfb0,
    InventoryPod=0x4d48,EntityReference=0x20,InventoryBlack=0x4c81;
constexpr uint8_t BlackMask=0x08;
constexpr unsigned MaxVariations=3,MaxVars=6,MaxPartsMask=0x1ff;
// The wire's 9-bit part field: 0x1ff is the resolved value of the game's "every part" (-1). The game's shader-variable
// calls index a model part, so the sentinel must go back to -1 there (gamePart below; game_offsets.md, same section).
constexpr uint16_t AllParts=0x1ff;
constexpr uint32_t gamePart(uint16_t part){return part==AllParts?0xffffffffu:part;}   // SvAdd/SvSet/SvExists part argument
// The model parts of an ArtPartsData: Array<part*> at +0x100 {int32 count, int32 capacity, data at +0x108} (RE atlas: its
// MsgEntityInit 0x22b3800 reserves the resource's count and 0x22b2130 appends each part with 0x1904030). The three calls above
// pass their part (other than -1) to 0x22b32e0, which calls slots +0x60, +0x50 and +0x58 of data[part] with no bound check: the
// game only ever gives it an index its own lookup by name (0x22b69b0) found in that ArtPartsData. A wire part is the SENDER's
// index in the SENDER's piece; the receiver's copy is made from its own piece with the same helper and ordinal (gear.h), which
// can be another model with fewer parts. data[count..capacity) is not a part (tester crash 2026-12-15: part 4 on a copy whose
// data[4] held a heap pointer; the call jumped into the heap). So a part goes to the game only when partOk says so.
constexpr uint64_t ApdParts=0x100,ApdPartArray=0x108,PartSlotKind=0x60,PartSlotA=0x50,PartSlotB=0x58;
constexpr uint32_t MaxModelParts=4096;
// Shader variables that are never copied: the camera's dither / fade (every part, the watcher's own), the suit colour (looks.h).
// The BB pod's animated shader events (game_offsets.md, "Gear looks and the BB pod light"): TargetParam
// EDSBBPodShaderFloat3Type.LightColor / EDSBBPodShaderFloat1Type.LightIntensity are the stress-driven inside light. The
// pair below the light is the pod's static bottom light (BottomLightColor/BottomLightIntensity, from the inventory
// resource's display colour), which a copy already has and which is not sent.
constexpr uint32_t HashDither=0x42a726aa,HashSuit=0x2967e719,HashLightColour=0x4358c509,HashLightIntensity=0x381eb25b,
    HashBottomLightColour=0x0978e0a1,HashBottomLightIntensity=0x2b11751d;
// ---- Values ----
// A half float (1-5-10), the wire's size for a shader value. Nothing: not finite or beyond 65504.
std::optional<uint16_t> toHalf(float);
float fromHalf(uint16_t);
uint64_t guidId(const uint8_t guid[16]);          // FNV-1a 64 of the 16 bytes
struct Var {
    uint32_t hash=0;uint16_t part=AllParts;uint8_t count=0;uint16_t half[4]{0,0,0,0};
    bool operator==(const Var& o) const {return hash==o.hash&&part==o.part&&count==o.count&&half[0]==o.half[0]&&half[1]==o.half[1]&&half[2]==o.half[2]&&half[3]==o.half[3];}
    bool operator!=(const Var& o) const {return !(*this==o);}
    bool sameKey(const Var& o) const {return hash==o.hash&&part==o.part;}
};
struct Piece {
    uint8_t index=0;                       // in the gear set it is sent with (receiver: in the set that came with it)
    std::vector<uint64_t> variations;      // ascending, no duplicates
    std::vector<Var> vars;                 // by (hash, part), no duplicates
    bool operator==(const Piece& o) const {return index==o.index&&variations==o.variations&&vars==o.vars;}
    bool operator!=(const Piece& o) const {return !(*this==o);}
    bool empty() const {return variations.empty()&&vars.empty();}
};
// The BB: stress in percent (steps of 5, 0xff unknown) and the pod. Sent only by a porter that has a pod.
constexpr uint8_t PctUnknown=0xff,FlagPod=1,FlagBlack=2;
struct Bb {
    uint8_t pct=PctUnknown,flags=FlagPod;
    bool operator==(const Bb& o) const {return pct==o.pct&&flags==o.flags;}
    bool operator!=(const Bb& o) const {return !(*this==o);}
};
struct Looks {
    std::vector<Piece> pieces;             // only pieces that have something to say, by index
    std::optional<Bb> bb;
    std::optional<packlook::Look> pack;    // the backpack under its load
    bool operator==(const Looks& o) const {return pieces==o.pieces&&bb==o.bb&&pack==o.pack;}
    bool operator!=(const Looks& o) const {return !(*this==o);}
    bool empty() const {return pieces.empty()&&!bb&&!pack;}
};
// The BB's tiers and the pod's light (Stranded Together bb_rules.hpp: hysteresis 35/30 and 70/65 percent).
enum class Tier:uint8_t{Calm=0,Uneasy=1,Stressed=2,Out=3};
const char* tierName(Tier);
Tier tierOf(const Bb&,Tier previous);
struct Light {bool on=false;float rgb[3]{0,0,0};float intensity=0;};
Light lightOf(Tier);
// The two shader variables of a light, as the pod's copy gets them (colour: 3 values, intensity: 1; every part).
std::vector<Var> lightVars(const Light&);
// ---- The porter's looks from memory ----
// One piece: its applied variations and live shader variables (nothing: the entity's ArtParts do not check out). A piece with
// nothing to say has an empty Piece.
std::optional<Piece> readPiece(const discovery::Sampler&,uint64_t entity,uint8_t index);
bool isPodEntity(const discovery::Sampler&,uint64_t entity);   // a component of the entity is a DSBBPodComponent
std::optional<Bb> readBb(const discovery::Sampler&,uint64_t porter);
std::optional<uint64_t> stressAt(const discovery::Sampler&,uint64_t porter);   // where his BB's stress is kept, a float; nullopt: he is not to be read
// What upsets it just now: each adds so much a second for so long. The game keeps a list of them beside the stress (0x2789c20 puts one in, 0x27f54c0 goes through them in every frame, both under the lock
// beside it), with what soothes it in the same list. A hard landing or a stumble is one of the first kind and lasts for seconds.
constexpr uint64_t ParamWorries=0x4340,ParamWorryList=0x4348,ParamWorryLock=0x4360,WorryBytes=0x20,WorrySoothes=4,WorryRate=0x14,WorryLeft=0x1c;constexpr int32_t WorryDeed=0,WorriesMost=64;
struct Worry { uint64_t at=0;int32_t kind=0;float rate=0,left=0; };            // at: where the seconds it has left are kept, a float
struct Worries { uint64_t lock=0;std::vector<Worry> all; };                 // lock: of the list, 0 when it is not to be read
Worries worries(const discovery::Sampler&,uint64_t porter);
// The porter's own pieces (gear::wornSources) in the order of the set that goes with them, and his BB.
Looks read(const discovery::Sampler&,const std::vector<uint64_t>& sources,uint64_t porter);
// The variation resources reachable from entities this game already holds, by id: the applied variation components' resources
// and the references a component's own resource holds (its first 0x200 bytes: a pointer, or an array {count, capacity, data}).
// Bounded; nothing is loaded.
std::map<uint64_t,uint64_t> resourcesOf(const discovery::Sampler&,const std::vector<uint64_t>& entities);
// The model parts of the entity's ArtPartsData (+0x180, vtable and owner checked); nothing: unreadable or out of bounds.
std::optional<uint32_t> modelParts(const discovery::Sampler&,uint64_t entity);
// Whether the game's shader-variable calls may be given `part` (the wire's) for this entity: every part (AllParts) when it has
// an ArtPartsData, else an index below modelParts whose part object has its vtable in the image's data and the three slots
// 0x22b32e0 calls in the image's code (the image's sections: Sampler::region).
bool partOk(const discovery::Sampler&,uint64_t entity,uint16_t part);
// ---- The wire ----
// The events for `looks`, at most `room` of them: the BB first, then each piece's variations, then its shader variables. What
// does not fit is left out (a receiver leaves such a piece as it is).
std::vector<ds::CargoEvent> encode(const Looks&,size_t room);
bool isEvent(const ds::CargoEvent&);       // one of the marked events
// The events that stood in front of the gear set. Nothing: one is malformed (a field out of range, a repeat, too many for a piece).
// `pieces`: the gear set's size, an index at or past it is malformed.
std::optional<Looks> decode(const std::vector<ds::CargoEvent>&,size_t pieces);
// A change goes out only after it has held for Stable ms (the porter's gear and the BB settle after a load), the first time at
// once when it has held, and again on `resend`. A shader value that creeps (0x32d5ae44 went 0.0204 to 0.0231 in some
// seconds, live) is never still: a read whose values are all within CreepStep of the one waited on counts as held, so a
// look goes out at once and then at each step; what it exactly came to goes out when nothing has moved for ExactMs.
constexpr float CreepStep=0.05f;
bool close(const Looks&,const Looks&);   // equal but for shader values up to CreepStep apart
class Sender {
public:
    static constexpr uint64_t Stable=2000,ExactMs=15000;
    bool due(const std::optional<Looks>& read,uint64_t now,bool resend);
    const std::optional<Looks>& sent() const {return sent_;}
private:
    std::optional<Looks> candidate_,exact_,sent_;uint64_t since_=0,exactSince_=0;
};
// ---- Dressing the copies ----
// The game's side (all on the game thread).
struct Target {uint8_t index=0;uint64_t copy=0,source=0;bool pod=false;};   // source: this porter's own piece the copy is made from
struct Api {
    std::function<bool(uint64_t entity)> valid;                                   // still the entity we mean
    std::function<std::vector<uint64_t>(uint64_t entity)> applied;                // ids of its applied variation components, ascending
    std::function<uint64_t(const Target&,uint64_t id)> resolve;                   // the variation resource of that id for this piece (0: none held)
    std::function<bool(uint64_t entity,uint64_t resource)> add;
    std::function<bool(uint64_t entity,uint64_t id)> remove;                      // false: no such component
    std::function<std::vector<Var>(uint64_t entity)> vars;                        // live entries, by (hash, part)
    std::function<bool(uint64_t entity,const Var&)> setVar;                       // add or set; false: refused
    // The copy has that model part (partOk; AllParts: every part). Asked before every variable with a part index; none given:
    // no part index is ever passed (only AllParts variables are set).
    std::function<bool(uint64_t entity,uint16_t part)> part;
};
struct Counters {unsigned adds=0,removes=0,vars=0,unresolved=0,refused=0,again=0,noPart=0;};
// One body. A step is called every StepMs; it makes at most one change.
class Dress {
public:
    static constexpr uint64_t StepMs=250,SettleMs=500,RecheckMs=2000,RetryMs=15000;
    // looks: what the player sent. targets: the copies on the body (a piece with nothing sent is left alone: a piece the
    // sender left out for room must not lose what the receiver's copy has).
    void step(const std::vector<Target>& targets,const Looks& looks,Api&,uint64_t now,const std::function<void(const std::string&)>& log);
    const Counters& counters() const {return n_;}
    // Nothing to do before the next look at what the game itself changed (RecheckMs).
    bool settled(uint64_t now) const {for(auto& [i,st]:states_)if(!st.done||now>=st.checkAt)return false;return true;}
    Tier tier() const {return tier_;}
private:
    struct State {
        uint64_t copy=0,changedAt=0,checkAt=0,retryAt=0;Piece want;bool done=false;std::map<uint64_t,uint64_t> unresolved;
        std::map<uint64_t,unsigned> lost;   // (hash, part) -> sets in a row that did not stay
        std::set<uint64_t> noPart;          // (hash, part) whose part this copy does not have (said once per copy and want)
    };
    // A variable the game itself writes on the copy (live: the backpack's 0x32d5ae44, set some 70 times in a minute and 0
    // again each time) is left to the game after this many sets in a row that did not stay, until another value is asked.
    static constexpr unsigned MostLost=5;
    std::map<uint8_t,State> states_;uint64_t next_=0;Tier tier_=Tier::Calm;std::optional<Bb> bb_;Counters n_;
    bool piece(const Target&,State&,Api&,uint64_t now,const std::function<void(const std::string&)>& log,const Piece& want);
};
// Several bodies, by player key. A key not listed any more is forgotten.
class Dressers {
public:
    struct Wearer {uint64_t key=0;std::vector<Target> targets;std::optional<Looks> looks;};
    void tick(const std::vector<Wearer>&,Api&,uint64_t now,const std::function<void(const std::string&)>& log);
    const Dress* of(uint64_t key) const {auto it=dresses_.find(key);return it==dresses_.end()?nullptr:&it->second;}
    size_t size() const {return dresses_.size();}
    bool settled(uint64_t now) const {for(auto& [k,d]:dresses_)if(!d.settled(now))return false;return true;}
private:
    std::map<uint64_t,Dress> dresses_;
};
// Whether a look at the bodies can be skipped: the same players with the same looks on the same copies as at the last one, every
// dress settled, and that look less than RecheckMs ago. Finding a piece's copy reads the porter's whole gear.
class Idle {
public:
    struct Shown {
        uint64_t key=0;Looks looks;std::vector<std::pair<uint64_t,uint64_t>> copies;
        bool operator==(const Shown& o) const {return key==o.key&&looks==o.looks&&copies==o.copies;}
    };
    bool skip(uint64_t porter,std::vector<Shown> shown,bool settled,uint64_t now){
#ifndef MUTANT_GEARLOOK_IDLE_BLIND
        const bool same=porter==porter_&&shown==shown_;
#else
        const bool same=true;(void)porter;
#endif
        if(at_&&same&&settled&&now-at_<Dress::RecheckMs)return true;
        porter_=porter;shown_=std::move(shown);at_=now;return false;}
private:
    uint64_t porter_=0,at_=0;std::vector<Shown> shown_;
};
// Windows only: the pinned calls (refused when the bytes differ).
Api nativeApi(discovery::Sampler&,std::function<std::vector<uint64_t>(const Target&)> sources);
}
