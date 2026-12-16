#pragma once
// The state of the enemy animation and the final pose (enemyanim.h, enemypose.h, posehook.h; sync=authority),
// Runtime::animState: read only by mod_runtime_registry.cpp, so a change here recompiles that part alone. The rules, the
// binding types (AnimBind, AnimMine, AnimShots, AnimHeard, PoseShape) and the functions are in runtime.h.
#include "runtime.h"
#include "skeleton.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::EnemyAnimState {
    std::map<uint64_t,AnimShots> animShots;uint64_t animShotsSaid=0,animShotsFired=0,animShotsRefused=0;
    std::map<uint64_t,AnimMine> animMine;std::map<uint64_t,AnimBind> animPuppets;std::map<uint64_t,AnimHeard> animHeard;
    bool animMsgTried=false;uint64_t animEventsSaid=0,animEventsReplayed=0,animBlocksSaid=0,animBlocksWritten=0,animTickAt=0,animNoteAt=0,animSent=0,animHeardN=0,animRefused=0,animOps=0,animPlaces=0,animMismatch=0,animStale=0;
    bool animSettersOk=false,animSettersTried=false,animWrites=true,animCameraCopied=true;   // animCameraCopied: the authority's Distance_To_Camera too (`enemyanim camera off|on`)
    bool animSkipDirty=false;   // animWrites: `enemyanim write off` (lab): puppets placed only, the control
    bool animDumpAll=false;   // `enemyanim dump all|off` (lab): the dumps below for every copy, not the two nearest this porter
    uint64_t animDumpAt=0;std::set<uint64_t> animDescribed;   // entities whose ENEMYBIND line was written
    uint64_t animWorld=0,animTickedAt=0,animRevoked=0;   // the porter the bindings were made in; when the tick last saw them; bindings found stale
    std::map<uint64_t,PoseShape> poseShapes;   // by skeleton (cleared with the world)
    mod::enemypose::Encoder poseEnc;mod::enemypose::Player posePlay;std::map<uint64_t,uint32_t> poseHeardLayout;
    std::map<uint64_t,mod::posehook::Attachment> poseAttached;   // member -> its puppet entity (and the actor and class that prove it) whose handlers are wrapped here
    std::set<uint64_t> poseEncKeys;                               // members the encoder holds a pose of (part keys too)
    std::map<uint64_t,uint64_t> posePartBase;                     // a skeleton's part key (enemypose::partsOf) -> its member's key
    std::vector<mod::posehook::Attachment> poseLeft;             // detaches that did not finish (a worker held the entity's lock): asked again each tick
    // Other players' skeletons (skeleton.h): per player, their body's wrap, its fade and the last pose shown.
    struct SkelBody {mod::posehook::Attachment at;mod::skeleton::Fade fade;std::optional<mod::skeleton::Pose> last;bool mismatchTold=false;uint64_t animModel=0,animEntity=0,animTryAt=0;};   // animModel: the SkinnedModel registered with the animate hook (animpose.h)
    std::map<uint64_t,SkelBody> skelBodies;std::vector<std::pair<uint64_t,mod::posehook::Attachment>> skelLeft;   // left: player id, a detach to finish
    std::set<uint64_t> skelDescribed;uint64_t skelLogAt=0,skelNoteAt=0,skelSaid=0,skelNoRoom=0,skelShown=0,skelMismatch=0,skelRefused=0,skelUnreadable=0;
    std::set<uint64_t> animLeft;bool animTried=false,animUp=false,animOverflowTold=false;   // animLeft: models whose removal from the animate hook's table was not drained yet
    std::string skelWhy,skelPorterWhy;uint32_t skelPorterLayout=0;bool skelLabOff=false;uint64_t skelCommandAt=0;   // skelLabOff: `puppet.skeleton off` (lab): bodies fade back to their controls
    bool poseOn=true,poseTold=false;uint64_t poseSaid=0,poseEntriesSaid=0,poseHeardN=0,poseShownN=0,poseRefused=0,poseMismatch=0;std::string poseWhy;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
