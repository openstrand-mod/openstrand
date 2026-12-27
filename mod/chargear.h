#pragma once
// Gear on character bodies (docs/design/character-choice.md stage 7, 3.4 and risk 6). A player drawn as a character (a
// cutscene actor, charbody.h) wears on the others' screens what their Sam body wears today: the copies gear.h makes of the
// backpack (and with it the carried cases, cargo_stack.h, which hang on the backpack copy), pouches, the hip crate, the BB
// pod, weapons on the backpack. gear.h hangs each copy on the body with the game's attach call and a helper name
// (HLP_Backpack, HLP_Bbp, ...). How the game finds a helper (static, build 13300582; game_offsets.md "Helpers on a character
// body"): the parent's SkinnedModel answers MsgGetOrientationHelper (0x23a2ad0); with ArtParts (0x1423900e0) it looks the name's
// hash up in the ArtPartsDataResource's OrientationHelpers (+0x110 count, +0x118 SkeletonHelpers refs; 0x22b6630) and, when no
// helper has that name, in the skeleton's JointNameHashToIndexMap (Skeleton +0x40; 0x22b6850): a JOINT name is a helper too,
// at the joint itself (identity matrix). A helper is a joint index and a matrix (OrientationHelper: Mat44 +0, Name +0x40,
// Index +0x48). A cutscene actor's art parts need not have Sam's helpers, but every offered body has Sam's 77 joint names
// in Sam's order (charbody.h validates it), so:
//   - Own:   the body has a helper of that name on the joint Sam's helper is on: the copy is attached by that name (the
//            body's own fit, as the game would place it);
//   - Joint: else the copy is attached to the joint Sam's helper is on, by the joint's name, and its attach mover is given
//            Sam's helper matrix as its local matrix (AttachToEntityMover_ExportedSetLocalMatrix: the piece = local x the
//            attach frame, 0x195df70/0x19333d0), adjusted by the body's gear fit (characters::gearFitFor). The game then moves
//            the copy with the body's joint every frame, as it moves Sam's gear; nothing is placed by us per frame;
//   - Measured: Sam's helper is not on a joint of the pose's skeleton (live: the porter lists HLP_Hcuf on joint 79 of 77): this
//            porter's own piece is measured on the joint it stands nearest, and the copy hangs there at that offset;
//   - None:  none of these, or the body lacks the joint: that piece is not made on this body (said once).
// Stranded Together (TrollTaylor/stranded-together@89858fc, native/mod/partner_gear.cpp and real_body.cpp PlaceGear,
// docs/real-partner-body.md 12, 13, 26, 39) places every gear piece relative to a joint of the body each frame in its animate
// hook; the idea of hanging Sam's gear on the character's matching joint is theirs. We let the game's own attach mover do it.
//
// Pure apart from the reads (a discovery::Sampler, fake memory in the test). Game thread.
#include "gear.h"
#include "../common/characters.h"
#include <cstdint>
#include <optional>
#include <string>
#include <set>
#include <functional>
#include <vector>
namespace mod::chargear {
using gear::Mat44;
// Layout read (build 13300582; re.py: SkinnedModel, SkinnedModelResource, ArtPartsData(Resource), SkeletonHelpers,
// OrientationHelper, Skeleton, Joint).
constexpr uint64_t SkinnedModelVtable=0x3d0adb8,SkinnedModelResourceVtable=0x3d0abf0,ArtPartsDataVtable=0x3cf2b18,
    ArtPartsDataResourceVtable=0x3cf3250,SkeletonHelpersVtable=0x3c11780;
constexpr uint64_t EntityArtParts=0x180;                       // the entity's ArtParts component the helper lookup takes first (0x23900e0)
constexpr uint64_t ModelResource=0x30,ResourceArtParts=0x30,ResourceHelpers=0x40;   // SkinnedModel.Resource; SkinnedModelResource.ArtPartsDataResource, .Helpers
constexpr uint64_t ArtOrientationHelpers=0x110;                // ArtPartsDataResource.OrientationHelpers (Array: count +0, data +8)
constexpr uint64_t HelpersArray=0x20,HelperStride=0x50,HelperName=0x40,HelperIndex=0x48;   // SkeletonHelpers.Helpers; OrientationHelper
constexpr uint64_t PoseModelMatrices=0x40,ModelMatrixStride=0x40,ModelMatrixTranslation=0x30;   // a pose's model matrices (begin pointer)
constexpr unsigned MaxHelperSets=32,MaxHelpers=512,MaxJoints=1024;   // the giant of a boss has more than 256
struct Helper {std::string name;int joint=-1;Mat44 matrix{};};
// What a body's model resolves a helper name to: its helpers (in lookup order) and its skeleton's joint names.
struct Model {
    std::vector<Helper> helpers;
    std::vector<std::string> joints;
    const Helper* helper(const std::string& name) const {for(auto& h:helpers)if(h.name==name)return &h;return nullptr;}
};
// The helpers and joint names of an entity's SkinnedModel, as the game's lookup sees them; nothing when the model, its
// resource or its skeleton does not check out (vtables, bounded counts, readable names). The joints are the current pose's
// skeleton's (the one charbody validates).
std::optional<Model> readModel(const discovery::Sampler&,uint64_t entity);
enum class Route:uint8_t {None,Own,Joint,Measured};
const char* routeText(Route);
struct Anchor {
    Route route=Route::None;
    std::string at;                // the name the attach call is given (Own: the helper; Joint: the joint)
    Mat44 local{};                 // Joint: the copy's local matrix in the joint's frame (Sam's helper matrix, fitted)
    int joint=-1;                  // the joint it hangs on
    int samJoint=-1;               // the joint of Sam's it hangs on there (the lab check measures this porter's piece on it)
    float scale=1.f;               // the body's gear fit scale: a piece's own offset from its helper (the baby) is scaled by it
};
// The identity Mat44.
Mat44 identity();
// a x b in the game's row convention (rows: axes, then the translation row): `a` given in `b`'s frame.
Mat44 multiply(const Mat44& a,const Mat44& b);
// The inverse of a rotation and translation (rows): the lab check compares a copy with it too, so a setter that takes the
// inverse of the placement shows as such at the first look.
Mat44 rigidInverse(const Mat44&);
// Sam's helper matrix as it goes on the body: its translation scaled by fit.scale and moved by fit.offset (metres, in the
// joint's frame); the rotation as it is.
Mat44 fitted(const Mat44& samHelper,const characters::GearFit&);
// Where the piece Sam wears at `helper` hangs on a body (see the top of this file). sam: Sam's model (this game's porter);
// body: the character body's model.
Anchor anchorFor(const std::string& helper,const Model& sam,const Model& body,const characters::GearFit&);
// Measured: a helper Sam's model does not list (live: HLP_Hcuf, which the porter's cuff hangs on, is not among the 31
// helpers of the porter's art parts). Where this porter's own piece stands now in the frame of each of its joints
// (`locals`, by joint; nothing where it did not read): the joint it stands nearest, or -1.
int nearestJoint(const std::vector<std::optional<Mat44>>& locals);
// That piece on a body: hung on the body's joint of the same name as Sam's joint `samJoint`, at `local` (fitted). None when
// the body lacks the joint.
Anchor measuredAnchor(int samJoint,const Mat44& local,const Model& sam,const Model& body,const characters::GearFit&);
// Which body a player's gear is on (gear.h Mirrors, and the carried cases): the character body while it is shown for them,
// none while one is being made for them (a copy made on the Sam body now would be removed again moments later: the game
// crashed once on a copy replaced right after it was made, game_offsets.md "Culling job and a drawable that left the
// tree"), else their Sam body.
uint64_t gearBody(uint64_t samBody,uint64_t characterBody,bool characterLoading);
// Where a copy stands in the frame of the joint it hangs on, read from the game: the body's world pose, the joint's model
// matrix (model space) and the copy's world pose. Nothing when any is not a pose. For the lab line that checks a copy sits
// where its anchor says (the expected local is Anchor::local).
std::optional<Mat44> measured(const gear::Node& body,const Mat44& jointModel,const gear::Node& copy);
// Millimetres between the translations of two matrices.
double offMm(const Mat44&,const Mat44&);
// The joint's model matrix (model space) of an entity's current pose (SkinnedModel pose index, its model matrices).
std::optional<Mat44> jointModel(const discovery::Sampler&,uint64_t entity,int joint);

// --- The player's own gear on the self body (docs/design/character-choice.md 3.8, stage 9 follow-up) ---
// While the self body stands in for Sam, gear.h's Mirrors put copies of this porter's own gear on it under SelfGearKey (the same
// copies, places and fit as another player's character body wears). The porter's own pieces keep existing on his hidden skeleton and
// would draw a second time: SourceHider hides exactly the pieces that have a copy on the self body, once each, and puts every one
// of them back the moment the body stops standing in (a load, the room, the clothes change, a cutscene, the setting off).
constexpr uint64_t SelfGearKey=~uint64_t(0);
// The set of pieces the self body wears. The backpack is left out when the cases cannot be drawn on its copy (the copy brings none:
// gear.h's empty carrier, cargo_stack.h draws the cases): the porter's own backpack then stays, with the cargo it carries.
gear::WornSet selfWorn(const gear::WornSet& worn,bool casesDrawn);
// While Sam's part mask hides Sam, the game hides the BB pod (and the baby) too: they follow Sam's pod part. They are still worn
// gear, so the nodes of the pod's helper are marked shown for the plan, the set sent and the copy. True for the helper of the pod.
bool podFollowsMask(const std::string& helper);
// The copies live on the self body as long as charbody keeps it live, not only while it stands in for Sam: under the ground while it
// latches or the camera is inside it, hidden while the game changes Sam's clothes or hides him (the copies follow the body's
// visibility), and they come back with it at once. Live 2026-12-17 (a field clothes change, and the camera against a wall): listed
// only while the body stood in, the copies came off and were made again about 4 s after it stood in again, and meanwhile the porter's
// own pack drew on his hidden skeleton, off the character's back. Only the porter's pieces are hidden while it stands in (SourceHider).
// on: character_gear and self_character; live: the self body while charbody keeps it live (0: none); standing: the body while it
// stands in for Sam (0: not now). The body the own copies are on (0: none: the self wearer is not listed and its copies come off).
uint64_t selfGearBody(bool on,uint64_t live,uint64_t standing);
// The first stand-in of a body waits for its copies (Sam stays shown, the body latched under the ground), so a body never stands in
// with the porter's own pieces drawing beside it: until the copies of the plan are made, at most WaitMs after it could first have
// stood in (a load holds the copies for gear.h's settle time, about 2 s longer than the body's own quiet time and latch).
class SelfWait {
public:
    static constexpr uint64_t WaitMs=12000;
    // body: the live self body (0: none); could: it would stand in now (posed, the gate shows, not frozen); wanted: the porter shows
    // gear the self body wears; made: the copies on this body are made (a plan taken and every piece of it tried). True: it may stand
    // in. After a body stood in once it never waits again (a gear change in play is followed piece by piece).
    bool ready(uint64_t body,bool could,bool wanted,bool made,uint64_t now);
    bool stood(uint64_t body) const {return body&&body==body_&&stood_;}
    unsigned waits() const {return waits_;}       // bodies that waited for their copies
    unsigned timeouts() const {return timeouts_;} // ... and stood in without them after WaitMs
    uint64_t waitedMs() const {return waited_;}   // how long the last one waited
private:
    uint64_t body_=0,since_=0,waited_=0;bool stood_=false,waiting_=false,timing_=false;unsigned waits_=0,timeouts_=0;
};
// This porter's own pieces that go while the self body stands in: each with a copy on it (by the helper the copy hangs for), and his
// boots (gear::bootsEntity; 0: none). The boots are an entity of their own on no helper, and every character has shoes on already: both
// pairs were drawn and stuck out of each other as he ran (a tester, 2026-12-27; seen live gs63).
std::vector<uint64_t> ownPieces(const std::vector<gear::Piece>& plan,const std::set<std::string>& copied,uint64_t boots);
// Only what is on the back: a case at a hip or an arm is on the porter, not on the pack. Counted with those the load did not match its own
// list, and every case went into the two wide columns that are for a load nobody has measured (a tester, 2026-12-27). P: carryplace::Placed.
template<class P> void keepOnBack(std::vector<P>& placed){
    constexpr uint8_t BackPackSlot=1;   // the game's slot kinds
#ifndef MUTANT_CHARGEAR_HIP_COUNTS
    std::vector<P> back;for(auto& p:placed)if(p.slot==BackPackSlot)back.push_back(p);
    placed.swap(back);
#else
    (void)placed;(void)BackPackSlot;
#endif
}
class SourceHider {
public:
    // What one of the porter's own pieces reads as: shown, and whether it is still his worn gear (a child of the porter). The cargo
    // menu hangs his gear on the resident double for its preview and back: a piece we hid that left him is shown again at once.
    struct State {bool shown=false,worn=false;};
    struct Api {
        std::function<std::optional<State>(uint64_t entity)> state;   // nothing: not readable as a gear entity at all
        std::function<void(uint64_t entity,bool on)> show;
    };
    // sources: this porter's own pieces that have a copy on the self body now; hide: the body stands in for Sam.
    // Every source that is worn and shown is hidden (again, when the game showed it again); a piece we hid that is no longer a
    // source, no longer worn (the cargo menu moved it), or every one when hide is false, is shown again (only when it reads and is hidden).
    void tick(const std::vector<uint64_t>& sources,bool hide,Api& api);
    void forget(){hidden_.clear();}                 // a new world: its entities are gone, none is touched
    size_t hidden() const {return hidden_.size();}
    bool hides(uint64_t entity) const {return hidden_.count(entity)!=0;}   // a piece we hid still counts as the porter's shown gear (the plan, the set sent)
    unsigned hides() const {return hides_;}
    unsigned rehides() const {return rehides_;}
    unsigned restores() const {return restores_;}
private:
    std::set<uint64_t> hidden_;unsigned hides_=0,rehides_=0,restores_=0;
};
// The self body's gear is never solid. Each copy gear.h makes is the game's own piece made again from its resource, and it
// brings that piece's collision with it; on the self body it stands where the porter stands and shoves him: a player drawn
// as Deadman or Fragile who stood still slid away, 28 m in 16 s on open ground (live 2026-12-21; 0 m with character_gear off,
// and none as Sam). The game's own switch, Entity::SetCollisionEnabled (charbody.h, as passenger.h's RiderBodies uses it).
class SelfUnsolid {
public:
    struct Api {
        std::function<std::optional<bool>(uint64_t entity)> solid;   // nothing: not read, or its class has a switch of its own
        std::function<void(uint64_t entity,bool on)> set;
    };
    // pieces: every entity worn on the self body now (its gear copies and what they bring). Each that reads solid is switched
    // off, again when something turned it back on. Returns how many were switched this tick.
    unsigned tick(const std::vector<uint64_t>& pieces,const Api&);
    unsigned switched() const {return switched_;}     // all ticks
    unsigned unread() const {return unread_;}         // pieces whose collision would not read (their class's own switch): left as they are
    size_t off() const {return off_.size();}          // the pieces switched off that are still worn
private:
    std::set<uint64_t> off_;unsigned switched_=0,unread_=0;
};
}
