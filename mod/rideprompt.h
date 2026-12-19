#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include "codepins.h"

namespace mod::discovery { class Sampler; }
namespace mod::rideprompt {
constexpr uint32_t NoActor = 0x1fffff;
constexpr uint64_t FreshMs = 150;
// The game's ride prompt (build 13300582): the action object's vtable, the icon provider and start calls, and the
// request/action fields the hooks read or write.
constexpr uint64_t RideActionVtable=0x3d82cf8,IconProviderCall=0x279d870,RideStartCall=0x27d5a80;
constexpr uint64_t RequestActor=0x98,RequestStart=0x24,RequestReach=0x50;
// The icon provider's own stores the hooks rely on (the icon 5 and its crossed-out byte, the target actor and reason, the disable
// latch) and the start's state stores: checked, never patched.
constexpr uint64_t IconCrossedAt=0x279e693,IconTargetAt=0x279e6ec,LatchAt=0x279e9a5,StartStoresAt=0x27d5b97;
// The hooked calls and the sites above, with the Xbox app's own bytes (docs/design/xbox.md).
const codepins::Table& pinTable();
// Why an offer did or did not match an actor at a time. Diagnostics only: the hooks record it, nothing decides by it.
enum class Mismatch { None, NoOffer, InvalidActor, OtherActor, Stale };
const char* mismatchName(Mismatch);
// What an entity's +0x314 GameActor id says about the vehicle behind it. The game's ride prompt is built from the body's
// actor (the icon provider reads entity+0x314; its slot 3/6 path reads the body's actor at entity+0x8a8 and leaves with
// no icon when there is none), so a pooled display vehicle (Display) can never be its target, while a real vehicle
// (garage, placed, saved, parked copy, follower) is Native. Observation only: this never writes an id.
enum class Backing : uint8_t { Unreadable, None, Display, Native };
Backing backing(uint32_t actor, bool readable);
const char* backingName(Backing);

// The local actor-backed follower that may stand in for a pooled display vehicle as the game's Use Vehicle prompt
// target (vehicle_drive_apply's "ydrive-<player>", drivenative.h). The display body has no GameActor (its entity id is
// the 0x1fffff sentinel), while the follower is a real vehicle of this game with its own local GameActor id. The prompt's
// icon and start calls read the game's chosen actor; publishing this local id lets the existing interception match it,
// and the existing passenger path (J) boards the follower. Read only: no id is written or invented. Every check fails
// closed, and the first failure is named for the log.
//
// Requirements, all checked before publishing (the task's list): vehicle_drive_apply is on; the exact current
// DriveSlot belongs to the same player and is following/attaching; the follower's kind is the displayed kind; the
// game's copies hold ydrive-<player> with an entity and a GameActor; that entity is a live truck/bike of that kind;
// the actor's id (+0x8), the entity's actor id (+0x314) and the entity's actor backreference (+0x8a8) agree and are a
// valid local 21-bit id (never the sentinel, never an id above 21 bits); the actor's weak entity pointer (+0x68) points
// back at that entity; the porter is within passenger reach of the follower and at a boardable height; the prompt is
// otherwise eligible; and no save is busy. The copy must not carry the game's "used" bit (this porter has not driven
// it); the DriveSlot, not this porter, owns it and its save lifetime is the driver's.
enum class LocalBlocker : uint8_t {
    None, NotApplied, NotEligible, SaveBusy, NotVehicle, NoSlot, WrongOwner, SlotInactive, KindMismatch,
    NoCopy, CopyUsed, EntityKind, ActorUnreadable, ActorInvalid, ActorMismatch, BackrefMissing, ActorOwnsOther,
    PoseUnreadable, Unreachable, Height, HeldOther
};
const char* localBlockerName(LocalBlocker);
struct LocalRequest {
    bool applied=false;                 // vehicle_drive_apply is on
    bool nativeEligible=false;          // prompt installed, rider pose on, on foot, permitted, not driving
    uint64_t heldEntity=0;              // a continuing ride must use exactly the previously held vehicle
    bool saveBusy=false;                // a save is pending, queued or being written (saveguard.h)
    bool porterRead=false;              // the local porter's pose was read
    std::array<double,3> porter{};      // game axes
    bool canMove=false;                 // the game's player teleport is available (passenger.h board)
    uint64_t player=0;                  // the displayed vehicle's relay player id (never a remote id used as an actor)
    bool slotPresent=false;             // driveSlots holds this player at all
    uint64_t slotPlayer=0;              // the owner that slot belongs to (must equal player)
    bool slotActive=false;              // the slot is attaching/following, not idle/released
    uint8_t slotKind=0;                 // the kind that DriveSlot was made for
    uint8_t displayKind=0;              // the kind the display vehicle shows
    bool copyPresent=false;             // the game's copies hold ydrive-<player>
    uint64_t copyActor=0;               // its GameActor pointer (never treated as an id)
    uint64_t copyEntity=0;              // its entity
    bool copyUsed=false;                // the game's "used" bit: this porter drove the copy
};
struct LocalFollower {
    bool ok=false;
    LocalBlocker blocker=LocalBlocker::NotApplied;
    uint32_t actor=0;                   // the local GameActor id to publish
    uint64_t actorPtr=0;                // the local GameActor pointer it was read from (checked again when publishing)
    uint64_t entity=0;                  // the real vehicle to board
    uint8_t kind=0;
    std::array<double,3> at{};          // the follower entity's position, game axes
    std::array<float,9> rows{1,0,0,0,1,0,0,0,1};
    double distance=1e9;                // porter to follower, across the ground
};
LocalFollower localFollower(const discovery::Sampler&, const LocalRequest&);
// Counters and last values from the game's prompt hooks and this module's offers. Atomics because the game thread
// writes them in the hooks while the runtime tick reads them. The runtime logs a snapshot, bounded in time.
struct Diagnostics {
    std::atomic<uint64_t> icons{0}, iconMatches{0}, rideIcons{0}, starts{0}, startsAccepted{0}, startsPressed{0}, takes{0}, takeHits{0};
    std::atomic<uint32_t> published{0}, iconActor{0}, startActor{0};
    std::atomic<int32_t> iconSlot{-1}, iconId{-1}, iconMismatch{int(Mismatch::NoOffer)}, startMismatch{int(Mismatch::NoOffer)};
};
class Offer {
public:
    void publish(uint32_t actor, uint64_t now);
    bool lift(int slot, int icon, uint32_t actor, uint64_t now) const;
    bool press(uint32_t actor, uint64_t now);
    bool take(uint32_t actor, uint64_t now);
    // The offer's own match result against `actor` at `now` (the diagnostics' reading of `matches`).
    Mismatch why(uint32_t actor, uint64_t now) const;
    Diagnostics& diagnostics() { return diagnostics_; }
    const Diagnostics& diagnostics() const { return diagnostics_; }
private:
    static bool matches(uint64_t value, uint32_t actor, uint64_t now);
    std::atomic<uint64_t> offer_{0}, press_{0};
    mutable Diagnostics diagnostics_;
};
// Hook the game's RideOn icon and start slots. Existing offers expire if the passenger tick stops.
void install(discovery::Sampler&);
Offer& offer();
}
