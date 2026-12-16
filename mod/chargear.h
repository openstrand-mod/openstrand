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
constexpr unsigned MaxHelperSets=32,MaxHelpers=512,MaxJoints=256;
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
}
