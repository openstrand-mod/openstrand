#pragma once
// Looks on character bodies (docs/design/character-choice.md stage 8, 3.3 and 3.6, risk 13; config `character_looks`). A
// player drawn as a character (charbody.h) is dressed from the looks they send (looks.h) with the body's fit row
// (characters::Fit) deciding what fits:
//   - the suit colour on no body (no character's model reads the game's suit colour variable, live 2026-12-17), and on the carrier's
//     raised hood only what the body shows (so the hood matches the suit under it); the exos tint never on the body itself (its art
//     parts are not the porter suit's; it goes on the carrier below),
//   - the head items: Sam's cap and glasses copies (gear.h, stage 7) are hidden on a body whose `cover` row says its own
//     mesh covers the head, and the cap under a drawn rain hood; elsewhere they stay and take the sender's colours,
//   - the exoskeleton and the rain hood through an "exo carrier": a hidden Sam body (`demo_sam_clean`, the table's Sam row:
//     the porter suit's own 107 art parts and no mesh controller, so parts we set stay set) placed on the character body,
//     posed with the body's own registration (same rig, fit and latched bone lengths: its joints are the body's), showing
//     only the skeleton pieces the sender wears and, on a porter-suit body, the hood of the sender's type while it is up,
//   - the name tag at the body's own head height (its head joint, else the `tag_height_mm` column).
// The sender reads its skeleton type from the mesh controller's reason-5 bits (the inventory update's) and its hood from
// the hood state machine, and sends both in the looks event's flag byte (looks.h).
//
// Facts from Stranded Together (TrollTaylor/stranded-together@89858fc; docs/real-partner-body.md sections 32 "the exo
// carrier", 37 "rain hood", 48 "head cover", 50 "hood only on porter suits"; native/mod/exo_parts.hpp, body_fit.hpp,
// partner_gear.cpp): the carrier idea, the skeleton types' mesh keys, the porter suit's part indices and parents, the hood
// state values and parts, the show rules (tint first or 2 s, three pose writes, 10 s linger). Our own code; the addresses
// were checked in the RE atlas.
//
// Game-free apart from the reads (a discovery::Sampler, fake memory in the test) and nativeChecks (Windows).
#include "looks.h"
#include "discovery.h"
#include "entityspawn.h"
#include "puppet.h"
#include "../common/characters.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::charlooks {
// ---- The sender: skeleton type and hood ----
enum class Exo:uint8_t {None=0,Power=1,AllTerrain=2,Speed=3,Support=4};
constexpr uint8_t ExoTypes=5;
const char* exoText(Exo);
// The skeleton pieces' mesh keys (EDSPlayerMesh), whose bits the inventory update (0x2805ce0) sets with SetPartVisible
// reason 5 by the worn skeleton's kind: speed 32, 38, 39, 41 shown; all-terrain 32, 38, 40, 41; power 32, 42, 43; support
// 86, 87; none: 32 and 86 hidden (their children keep their bits).
constexpr unsigned KeyMain=32,KeySub=38,KeySpeed=39,KeyPile=40,KeyBattery=41,KeyHeavy=42,KeyHeavyEmission=43,KeySupport=86,KeySupportEmission=87;
struct Pieces {bool main=false,sub=false,speed=false,pile=false,battery=false,heavy=false,heavyEmission=false,support=false,supportEmission=false;};
// The type the pieces show; nothing when they show no known type (right after a load every piece reads shown for a moment):
// the sender keeps the type it had.
std::optional<Exo> classify(const Pieces&);
// The mesh controller (porter +0xa60; the inventory update's `lea r13,[rax+0xa60]` at 0x2805d86): mask[k] at +0x348+8k, bit
// `reason` set = hidden for that reason (SetPartVisible 0x26b4d80). Nothing: the porter or the masks do not read.
constexpr uint64_t PorterController=0xa60,ControllerMasks=0x348;
constexpr unsigned ReasonInventory=5;
std::optional<Pieces> readPieces(const discovery::Sampler&,uint64_t porter);
// The hood state machine (0x28125a0, on the inventory component): state +0x4970 (0 down; 1, 2 getting ready; 3-5 raising;
// 6, 7, 8, 10 up; 9, 11, 12 lowering), type +0x4a88 (0 porter, 1 oxi, 2 sea otter).
constexpr uint64_t HoodState=0x4970,HoodType=0x4a88;
constexpr uint8_t HoodTypes=3;
bool hoodUp(uint32_t state);   // drawn up on the other screens: from the raise (3) until the lowering starts (9)
struct Hood {bool up=false;uint8_t type=0;};
std::optional<Hood> readHood(const discovery::Sampler&,uint64_t porter);   // nothing: unreadable, or a type out of range
// Keeps the last known skeleton type through readings of no known type (none before the first).
class ExoReader {
public:
    Exo update(const std::optional<Pieces>&);
    Exo now() const {return last_;}
private:
    Exo last_=Exo::None;
};
// The worn skeleton and hood into a looks event's fields (looks.h); a hood without a known type is sent down.
void stamp(looks::Looks&,Exo,const std::optional<Hood>&);

// ---- The receiver: what a character body wears ----
struct BodyPlan {
    looks::Looks dress;                  // what the body's own Dress gets: never the suit colour (no body's model reads it), never exos
    uint8_t hoodSuit=looks::None;        // the suit colour the carrier takes (its raised hood is Sam's): the body's own, so the hood matches it
    bool hideCap=false,hideGlasses=false;
    bool hood=false;uint8_t hoodType=0;  // the raised hood, on the carrier (porter suits only)
    Exo exo=Exo::None;
    bool carrier() const {return exo!=Exo::None||hood;}
};
BodyPlan planFor(const characters::Fit&,const looks::Looks&);

// ---- The carrier's art parts (the porter suit's tree: part_sam_body_suiti, runtime indices) ----
constexpr unsigned CarrierParts=107,PartSuit=0,PartContainer=1,PartHead=52;
constexpr unsigned PartMain=32,PartBattery=33,PartSub=34,PartSpeed=35,PartPile=36,PartHeavy=37,PartHeavySub=38,PartHeavyEmission=39,
    PartSupport=50,PartSupportEmission=51;
constexpr unsigned HoodOnPart[HoodTypes]={54,71,69};   // porter, oxi, sea otter: the raised hood's part
struct Tree {std::vector<int> parent;std::vector<bool> shown;};   // per part: its parent's index (-1: top level), its own visible bit
// The tree is the porter suit's: 107 parts, 0, 1 and 52 at the top, the skeleton pieces under the container as the suit has
// them. Empty: fine; else why not.
std::string treeProblem(const Tree&);
bool hoodFits(const Tree&,uint8_t type);   // the type's hood part lies under the head container
std::vector<unsigned> skeletonParts(Exo);
// What to set: every part whose own bit differs from the plan, with the value it gets. Shown: the skeleton pieces of the
// type and the hood part, with the way up to the top; off: the suit body, every other top-level part, every other child on
// those ways, and every skeleton piece not asked (a piece is shown only with its skeleton parent). Other parts below an
// asked piece (the hood's lamps) are left as they are.
std::vector<std::pair<unsigned,bool>> partsToSet(const Tree&,Exo,int hoodPart);

// ---- The carriers' life ----
struct CarrierApi {
    std::function<uint64_t(const puppet::Transform&)> begin;   // 0: refused
    std::function<entityspawn::Poll(uint64_t token,uint64_t& entity)> poll;
    std::function<bool(uint64_t entity)> alive;
    std::function<void(uint64_t token,uint64_t entity)> end;
    std::function<void()> forgetWorld;
    std::function<bool(uint64_t entity,std::string& why)> accept;   // validation and collision off
    std::function<std::optional<Tree>(uint64_t entity)> tree;
    std::function<bool(uint64_t entity,unsigned part,bool on)> setPart;
    std::function<void(uint64_t entity,const puppet::Transform&)> place;
    std::function<void(uint64_t entity,bool)> visible;
    std::function<bool(uint64_t player,uint64_t entity)> pose;      // in the animate hook as the player's body (called every tick; true: in)
    std::function<bool(uint64_t entity)> unpose;                    // out of the hook (true: drained); before `end`
    std::function<uint64_t(uint64_t entity)> writes;                // pose writes the hook made on it so far
    std::function<bool(uint64_t player,uint64_t entity)> tinted;    // the sender's exos tint is on it (or none is due)
};
struct CarrierWant {
    uint64_t player=0,body=0;      // the character body it goes on (0: none: no carrier)
    bool shown=false;              // the body is shown
    puppet::Transform at;          // where the body is placed
    Exo exo=Exo::None;bool hood=false;uint8_t hoodType=0;
};
struct CarrierContext {uint64_t now=0,world=0;bool stopped=false,event=false;};
class Carriers {
public:
    static constexpr uint64_t LingerMs=10000,TintWaitMs=2000,LoadMs=20000,GapMs=1000,PartsRetryMs=1000;
    static constexpr unsigned WritesFirst=3,Tries=3;
    Carriers(CarrierApi api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)) {}
    void tick(const CarrierContext&,const std::vector<CarrierWant>&);
    void clear(const char* why);
    uint64_t entity(uint64_t player) const;        // the live carrier of that player (0: none)
    uint64_t shownEntity(uint64_t player) const;   // only while it is shown
    bool off() const {return off_;}
    size_t size() const {return slots_.size();}
    struct Counters {unsigned begun=0,live=0,refused=0,removed=0,shown=0,partsSet=0,lost=0;};
    const Counters& counters() const {return n_;}
private:
    struct Slot {
        uint64_t token=0,entity=0,body=0,startedAt=0,liveAt=0,unwantedAt=0,playedMs=0,posedAt=0,writesAt=0,partsTryAt=0;
        bool live=false,visible=false,posed=false,partsOk=false,hoodTold=false;
        Exo exo=Exo::None;int hoodPart=-1;std::optional<Tree> tree;
    };
    void say(const std::string& s){if(log_)log_(s);}
    void remove(uint64_t player,Slot&,const char* why);
    bool setParts(uint64_t player,Slot&,Exo,int hoodPart);
    CarrierApi api_;std::function<void(const std::string&)> log_;
    std::map<uint64_t,Slot> slots_;std::map<uint64_t,unsigned> failures_;
    uint64_t world_=0,lastNow_=0,nextBeginAt_=0;bool off_=false,ticked_=false;Counters n_;
};

// ---- The name tag ----
// Sam's tag stands 2.1 m over his feet (Runtime::labelPoint), about 0.4 m over his head joint. A body's tag: its head
// joint's height (model space, metres; a plausible one: 0.8..2.6) plus that, else 2.1 m plus the fit row's lift.
constexpr double SamTag=2.1,OverHead=0.4,HeadMin=0.8,HeadMax=2.6;
constexpr unsigned HeadJoint=31;   // JNT_C_B_008_Head in Sam's order (every offered body has it there)
double tagHeight(const characters::Fit&,std::optional<double> headZ);
// The body a player's name tag stands on: the character body shown in place of his Sam body, else the Sam body. Whatever
// character_looks says (that setting dresses the body; the Sam body is hidden while a character stands in, and a hidden
// body gets no tag, so v0.4.0 drew no name over any character).
uint64_t tagBody(uint64_t samBody,uint64_t characterBody);
// The tallest plausible head seen on one body: a crouch, a fall or a body not posed yet reads lower, the tag stays put.
class HeadHeight {
public:
    void feed(std::optional<double> z);
    std::optional<double> z() const {return z_;}
private:
    std::optional<double> z_;
};
// The head joint's height in the entity's model space (its newest model matrices); nothing: unreadable or not finite.
std::optional<double> readHeadZ(const discovery::Sampler&,uint64_t entity);

// The art parts of an entity of ours (its own ArtPartsData at +0x180: vtable, owner; the parts Array at +0x100, a part's
// parent at +0x18 and its own visible bit 0 of +0x2c, 0x22b8fe0) and the game's part setter 0x22b2770(apd, on, index) inside
// the model bracket 0x2391620(model, 1) .. 0x23966a0(model), as ApplyMeshControl 0x26d9120 calls it.
constexpr uint64_t EntityApd=0x180,ApdVtable=0x3cf2b18,ApdOwner=0x48,ApdEnabled=0x38,ApdParts=0x100,ApdPartArray=0x108,PartParent=0x18,PartFlags=0x2c;
constexpr uint64_t SkinnedModelVtable=0x3d0adb8;
constexpr uint64_t PartSetterRva=0x22b2770,ModelBracketRva=0x2391620,ModelBracketEndRva=0x23966a0;
constexpr uint32_t MaxParts=512;
std::optional<Tree> readTree(const discovery::Sampler&,uint64_t entity);
struct PartsApi {std::function<std::optional<Tree>(uint64_t entity)> tree;std::function<bool(uint64_t entity,unsigned part,bool on)> set;};
#ifdef _WIN32
// The code the reads above lean on, checked once (throws when the bytes differ: the reads stay off).
void nativeChecks(discovery::Sampler&);
PartsApi nativeParts(discovery::Sampler&);   // throws when the setter's bytes differ
#endif
}
