#pragma once
// How a porter's backpack looks under its load, on the copy a character body or another player's body wears (gear.h). The copy
// is made from the pack's resource, so it stands there as an empty one: the game picks one of the cover's sizes by the load (a
// part of the pack and one of its rain cover), shows or hides the pieces that hang on it, and stretches its frame out to the
// outermost case (live gs62: the cover's joint at 47 cm on the porter's pack, at 16 cm on the copy). The cases on it are drawn where
// they are on the porter (carry_place.h), so without this they stuck out of a folded pack with no cover over them.
//
// Read from the porter's own pack: which of its parts are drawn, the same for each piece that hangs on it, and the local
// joints of the frame (its cover, arms, leg and belts). The copy gets the parts by the game's own part setter (charlooks.h), and the joints
// by the animate hook (animpose.h) as a body does. The reading that the shown parts and the pack's skinned pose are what a copy
// lacks is Stranded Together's (TrollTaylor/stranded-together@f3d3242, docs/real-partner-body.md sections 13.2 and 13.4).
//
// Pure: memory through the Sampler, no game call.
#include "charfit.h"
#include "charlooks.h"
#include "discovery.h"
#include "enemypose.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
namespace mod::packlook {
constexpr unsigned Joints=42,FirstJoint=2,SentJoints=24;            // the pack's skeleton; joints 2..25: cover, arms, leg, belts
constexpr std::array<uint8_t,4> Moving{2,7,11,15};                  // the joints whose place moves with the load, too: cover, both arms, leg
// The pieces that hang on the pack, by the helper they hang at (the belt has none). A weapon there is not one of them.
enum Child:unsigned {Belt,Tools,Cover,PodPouch,Cylinder,ItemPouch,Children};
const char* helperOf(Child);
struct Parts {
    uint8_t n=0;                                                    // how many parts it has; 0: the piece was not there
    uint32_t on=0;                                                  // which are drawn
    bool shown=false;                                               // the piece itself (the pack's own is the mirror's business)
    bool operator==(const Parts& o) const {return n==o.n&&on==o.on&&shown==o.shown;}
};
struct Frame {
    std::array<std::array<float,4>,SentJoints> q{};
    std::array<std::array<float,3>,Moving.size()> t{};
    bool operator==(const Frame& o) const {return q==o.q&&t==o.t;}
};
struct Look {
    Parts pack;std::array<Parts,Children> child{};std::optional<Frame> frame;
    bool operator==(const Look& o) const {return pack==o.pack&&child==o.child&&frame==o.frame;}
};
constexpr unsigned MaxPackParts=32,MaxChildParts=10;
// The entities of the pieces that hang on `pack` (0: not there).
std::array<uint64_t,Children> childrenOf(const discovery::Sampler&,uint64_t pack);
std::optional<Look> read(const discovery::Sampler&,uint64_t pack);  // nothing: it does not read as a backpack with its parts
// The same but for a frame that sways: every rotation within TurnStep and every place within PlaceStep.
constexpr float TurnStep=0.04f,PlaceStep=0.01f;
bool close(const Look&,const Look&);
bool sane(const Look&);                                             // of the wire: counts in range, no part past them, unit rotations, places within 1.5 m

// What the copy lacks: a part to switch (piece: Children for the pack itself) or, with part < 0, a piece to show. In every frame the game
// shows and hides the pieces of a copy as an empty pack's (live gs63), but it leaves their parts alone: a piece that is hidden on the porter
// has all of its parts off, and one that is shown there is shown again in every frame.
struct Change {unsigned piece=Children;int part=-1;bool on=false;};
std::vector<Change> changes(const Look& copy,const Look& wanted);   // a piece with another number of parts is another model: left alone

// The local joints of the pack's model: read; the wanted frame over the copy's own; whether the places moved (the hook keeps
// them with the registration, animpose.h Registration::latch); the rotations as the board's snapshot.
struct Body {uint64_t model=0,skeleton=0;};
std::optional<charfit::Frame> readJoints(const discovery::Sampler&,uint64_t pack,Body&);
Frame frameOf(const charfit::Frame&);                               // of Joints joints
charfit::Frame over(const charfit::Frame& own,const Frame& wanted);
bool moved(const charfit::Frame& a,const charfit::Frame& b);
enemypose::Snapshot snapshot(uint64_t entity,const charfit::Frame&);

// The harness: the piece without a helper is skinned to the wearer's back, its joints named as his (hips, four of the spine, both
// shoulders) and one more, the pack's own place on the fourth of the spine. The game poses it on the porter so that every strap
// joint stands where the same joint of the body does. A copy's keeps the pose of somebody who stands: with the wearer seated the
// shoulder straps hung a metre and a half over his head (live gs77). Here the spine and the shoulders are the wearer's own local
// joints, and the hips stand where they put the pack's joint at the pack's origin.
constexpr unsigned HarnessJoints=9,HarnessHips=1,HarnessPack=8;
constexpr std::array<const char*,HarnessJoints> HarnessNames{"JNT_C_B_000_Root","JNT_C_B_001_Hips","JNT_C_B_002_Spine","JNT_C_B_003_Spine",
    "JNT_C_B_004_Spine","JNT_C_B_005_Spine","JNT_R_B_000_Shoulder","JNT_L_B_000_Shoulder","JNT_C_B_005_Backpack"};
constexpr unsigned WornFirst=2,WornJoints=6;                        // the joints of it that are the wearer's: spine 2..5 and the shoulders
struct Harness {
    uint64_t belt=0,wearer=0;Body model,body;                       // of the piece and of the wearer
    charfit::Frame own;std::array<uint16_t,WornJoints> at{};        // the piece's own joints; where the wearer keeps each of the six
};
// Nothing: the piece or the wearer's skeleton is not one with these joints (it stays as it is then).
std::optional<Harness> harnessOf(const discovery::Sampler&,uint64_t belt,uint64_t wearer);
std::optional<charfit::Frame> harnessPose(const discovery::Sampler&,const Harness&);   // as the wearer stands now; nothing: another model by now
}
