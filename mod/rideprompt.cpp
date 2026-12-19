#include "rideprompt.h"
#include "image.h"
#include "codepatch.h"
#include "codepins.h"
#include "gamelayout.h"
#include "passenger.h"
#include "providers.h"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace mod::rideprompt {
namespace {
constexpr unsigned ActorBits = 21;
bool valid(uint32_t actor) { return actor > 0 && actor < NoActor; }
uint64_t packed(uint32_t actor, uint64_t now) { return (now << ActorBits) | actor; }
Offer current;
}
Mismatch Offer::why(uint32_t actor, uint64_t now) const {
#ifdef MUTANT_RIDEPROMPT_WHY
    (void)actor; (void)now;
    return Mismatch::None;
#else
    const auto word = offer_.load();
    if (!word) return Mismatch::NoOffer;
    if (!valid(actor)) return Mismatch::InvalidActor;
    if ((word & NoActor) != actor) return Mismatch::OtherActor;
    const auto at = word >> ActorBits;
    if (!(now >= at && now - at <= FreshMs)) return Mismatch::Stale;
    return Mismatch::None;
#endif
}
const char* mismatchName(Mismatch m) {
    switch (m) {
        case Mismatch::None: return "match";
        case Mismatch::NoOffer: return "no offer";
        case Mismatch::InvalidActor: return "invalid actor";
        case Mismatch::OtherActor: return "other actor";
        case Mismatch::Stale: return "stale offer";
    }
    return "?";
}
Backing backing(uint32_t actor, bool readable) {
#ifdef MUTANT_RIDEPROMPT_BACKING
    (void)actor; (void)readable;
    return Backing::Native;   // mutant: a pooled display body's no-actor id counts as a real prompt target
#else
    if (!readable) return Backing::Unreadable;
    if (actor == 0) return Backing::None;
    if (actor == NoActor) return Backing::Display;
    if (valid(actor)) return Backing::Native;
    return Backing::Unreadable;
#endif
}
const char* backingName(Backing b) {
    switch (b) {
        case Backing::Unreadable: return "unreadable";
        case Backing::None: return "none";
        case Backing::Display: return "display";
        case Backing::Native: return "native";
    }
    return "?";
}
const char* localBlockerName(LocalBlocker b) {
    switch (b) {
        case LocalBlocker::None: return "none";
        case LocalBlocker::NotApplied: return "vehicle_drive_apply off";
        case LocalBlocker::NotEligible: return "the Use Vehicle prompt is not eligible here";
        case LocalBlocker::SaveBusy: return "a save is pending or running";
        case LocalBlocker::NotVehicle: return "not a truck or bike";
        case LocalBlocker::NoSlot: return "no DriveSlot for this player";
        case LocalBlocker::WrongOwner: return "the DriveSlot belongs to another player";
        case LocalBlocker::SlotInactive: return "the DriveSlot is not attaching or following";
        case LocalBlocker::KindMismatch: return "the follower kind differs from the vehicle shown";
        case LocalBlocker::NoCopy: return "the game holds no ydrive-<player> copy with an actor and entity";
        case LocalBlocker::CopyUsed: return "the game holds the follower as this porter's (used)";
        case LocalBlocker::EntityKind: return "the follower entity is not the vehicle class of that kind";
        case LocalBlocker::ActorUnreadable: return "the follower actor or entity actor id is unreadable";
        case LocalBlocker::ActorInvalid: return "the follower actor id is not a valid local 21-bit id";
        case LocalBlocker::ActorMismatch: return "the follower actor id differs from the entity's actor id";
        case LocalBlocker::BackrefMissing: return "the follower entity has no actor backreference to the copy's actor";
        case LocalBlocker::ActorOwnsOther: return "the follower actor's weak entity points at another entity";
        case LocalBlocker::PoseUnreadable: return "the follower pose is unreadable or not finite";
        case LocalBlocker::Unreachable: return "the follower is further than passenger reach";
        case LocalBlocker::Height: return "the follower is not at a boardable height";
        case LocalBlocker::HeldOther: return "the follower is not the held vehicle";
    }
    return "?";
}
LocalFollower localFollower(const discovery::Sampler& s, const LocalRequest& r) {
    LocalFollower out;
#ifdef MUTANT_RIDEPROMPT_HELD_GATE
    const bool holding = false;
#else
    const bool holding = r.heldEntity != 0;
#endif
    auto fail = [&](LocalBlocker b) { out.ok=false; out.blocker=b; return out; };
#ifndef MUTANT_RIDEPROMPT_FOLLOWER
    if (!r.applied) return fail(LocalBlocker::NotApplied);
    if (!holding && !r.nativeEligible) return fail(LocalBlocker::NotEligible);
    if (!holding && r.saveBusy) return fail(LocalBlocker::SaveBusy);
    if (r.displayKind != ds::Motorbike && r.displayKind != ds::Truck) return fail(LocalBlocker::NotVehicle);
    if (!r.slotPresent) return fail(LocalBlocker::NoSlot);
    if (r.slotPlayer != r.player || !r.player) return fail(LocalBlocker::WrongOwner);
    if (!r.slotActive) return fail(LocalBlocker::SlotInactive);
    if (r.slotKind != r.displayKind) return fail(LocalBlocker::KindMismatch);
    if (!r.copyPresent || !r.copyActor || !r.copyEntity) return fail(LocalBlocker::NoCopy);
    if (r.copyUsed) return fail(LocalBlocker::CopyUsed);
#ifndef MUTANT_RIDEPROMPT_HELD_ENTITY
    if (holding && r.copyEntity != r.heldEntity) return fail(LocalBlocker::HeldOther);
#endif
#endif
    // The entity is the vehicle class the DriveSlot was made for. A stale entity (streamed out, reused by another
    // class) fails here before any actor id is believed.
    const uint64_t entityVtable = s.base + (r.slotKind == ds::Motorbike ? game::DSVehicleMotorbike::Vtable
                                                                       : game::DSVehicleTruck::Vtable);
    uint64_t vtable = 0;
#ifndef MUTANT_RIDEPROMPT_FOLLOWER_KIND
    if (!s.read(r.copyEntity, &vtable, sizeof vtable) || vtable != entityVtable) return fail(LocalBlocker::EntityKind);
#else
    (void)s.read(r.copyEntity, &vtable, sizeof vtable);
    (void)entityVtable;
#endif
    // The actor's id (+0x8) and the entity's own actor id (+0x314) must both be valid, non-sentinel and equal. The
    // sentinel (0x1fffff, a pooled display body) and anything above 21 bits are refused: nothing remote or synthetic
    // can become a target.
    uint32_t actorId = NoActor, entityActor = NoActor;
    uint64_t backref = 0, weak = 0;
#ifndef MUTANT_RIDEPROMPT_FOLLOWER_ACTOR
    if (!s.read(r.copyActor + game::GameActor::Id, &actorId, sizeof actorId) ||
        !s.read(r.copyEntity + game::Entity::ActorId, &entityActor, sizeof entityActor))
        return fail(LocalBlocker::ActorUnreadable);
    if (!valid(actorId) || !valid(entityActor)) return fail(LocalBlocker::ActorInvalid);
    if (actorId != entityActor) return fail(LocalBlocker::ActorMismatch);
    // The vehicle entity names the actor at +0x8a8, and the actor's weak pointer (+0x68) names this entity. Either
    // half a link (a reused pointer, an actor promoted onto another body) is refused.
    if (!s.read(r.copyEntity + game::VehicleEntity::Actor, &backref, sizeof backref) || backref != r.copyActor)
        return fail(LocalBlocker::BackrefMissing);
    if (!s.read(r.copyActor + game::GameActor::EntityWeak, &weak, sizeof weak) ||
        weak != r.copyEntity + game::WeakPtrRTTITarget::Bias)
        return fail(LocalBlocker::ActorOwnsOther);
#else
    (void)s.read(r.copyActor + game::GameActor::Id, &actorId, sizeof actorId);
    (void)s.read(r.copyEntity + game::Entity::ActorId, &entityActor, sizeof entityActor);
    (void)s.read(r.copyEntity + game::VehicleEntity::Actor, &backref, sizeof backref);
    (void)s.read(r.copyActor + game::GameActor::EntityWeak, &weak, sizeof weak);
#endif
    // The follower's own place, read twice by Sampler::read for these sizes, finite.
    std::array<double,3> at{};
    std::array<float,9> rows{1,0,0,0,1,0,0,0,1};
    if (!s.read(r.copyEntity + game::Entity::Position, at.data(), 24) ||
        !s.read(r.copyEntity + game::Entity::Rotation, rows.data(), 36))
        return fail(LocalBlocker::PoseUnreadable);
    for (double v : at) if (!std::isfinite(v)) return fail(LocalBlocker::PoseUnreadable);
    for (float v : rows) if (!std::isfinite(v)) return fail(LocalBlocker::PoseUnreadable);
    if (!r.porterRead) return fail(LocalBlocker::NotEligible);
    const double dx = at[0] - r.porter[0], dy = at[1] - r.porter[1];
    const double distance = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(distance)) return fail(LocalBlocker::PoseUnreadable);
#ifndef MUTANT_RIDEPROMPT_FOLLOWER_REACH
    if (!holding && !(distance <= passenger::Reach)) return fail(LocalBlocker::Unreachable);
    if (!holding && passenger::board(r.porter[2], at[2], r.canMove) == passenger::Board::Refuse) return fail(LocalBlocker::Height);
#endif
    (void)holding;
    out.ok = true;
    out.blocker = LocalBlocker::None;
    out.actor = actorId;
    out.actorPtr = r.copyActor;
    out.entity = r.copyEntity;
    out.kind = r.slotKind;
    out.at = at;
    out.rows = rows;
    out.distance = distance;
    return out;
}
bool Offer::matches(uint64_t word, uint32_t actor, uint64_t now) {
    if (!valid(actor) || (word & NoActor) != actor) return false;
    const auto at = word >> ActorBits;
#ifndef MUTANT_RIDEPROMPT_STALE
    return now >= at && now - at <= FreshMs;
#else
    (void)now;
    (void)at;
    return true;
#endif
}
void Offer::publish(uint32_t actor, uint64_t now) {
    diagnostics_.published.store(valid(actor) ? actor : 0);
    offer_.store(valid(actor) ? packed(actor, now) : 0);
}
bool Offer::lift(int slot, int icon, uint32_t actor, uint64_t now) const {
    ++diagnostics_.icons;
    const bool rideSlot = (slot == 3 || slot == 6);
    if (rideSlot) {   // only the ride state's own slots say anything about this prompt; other calls would overwrite them
        ++diagnostics_.rideIcons;
        diagnostics_.iconSlot.store(slot);
        diagnostics_.iconId.store(icon);
        diagnostics_.iconActor.store(actor);
        diagnostics_.iconMismatch.store(int(why(actor, now)));
    }
    const bool ok = rideSlot && icon == 5 && matches(offer_.load(), actor, now);
    if (ok) ++diagnostics_.iconMatches;
    return ok;
}
bool Offer::press(uint32_t actor, uint64_t now) {
#ifndef MUTANT_RIDEPROMPT_TARGET
    if (!matches(offer_.load(), actor, now)) {
        diagnostics_.startActor.store(actor);
        diagnostics_.startMismatch.store(int(why(actor, now)));
        return false;
    }
#endif
    diagnostics_.startActor.store(actor);
    diagnostics_.startMismatch.store(int(Mismatch::None));
    ++diagnostics_.startsPressed;
    press_.store(packed(actor, now));
    return true;
}
bool Offer::take(uint32_t actor, uint64_t now) {
    ++diagnostics_.takes;
    const auto asked = press_.exchange(0);
    const bool ok = matches(asked, actor, now) && matches(offer_.load(), actor, now);
    if (ok) ++diagnostics_.takeHits;
    return ok;
}
Offer& offer() { return current; }
const codepins::Table& pinTable() {
    // The Xbox app's build (docs/design/xbox.md): the same arguments (rcx action, edx slot, r8 request), the same request and action
    // fields, in other registers (request r14, action r13) and order; its own bytes.
    static const codepins::Table sites{
        {"ride icon provider", IconProviderCall, {0x40,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0xb8,0xb0,0xc9,0x04,0x00,0xe8},
            {{"xbox",{0x40,0x53,0x56,0x57,0x41,0x55,0x41,0x56,0xb8,0x90,0xb3,0x06,0x00,0xe8}}}},
        {"ride icon and crossed-out byte", IconCrossedAt, {0xc6,0x46,0x09,0x01,0xc7,0x06,0x05,0x00,0x00,0x00,0x40,0x38,0x7e,0x09,0x74,0x06},
            {{"xbox",{0x41,0xc6,0x46,0x09,0x01,0x8b,0xf3,0x41,0xc7,0x06,0x05,0x00,0x00,0x00,0x45,0x38,0x7e,0x09,0x74,0x07}}}},
        {"ride icon's target and reason", IconTargetAt, {0x89,0x86,0x88,0,0,0,0x89,0x9e,0x98,0,0,0,0xc7,0x46,0x20,0x74,0x55,0x96,0x03,0x44,0x89,0x66,0x24},
            {{"xbox",{0x41,0x89,0x9e,0x98,0,0,0,0x41,0xc7,0x86,0x88,0,0,0,0x01,0,0,0,0x41,0xc7,0x46,0x20,0x74,0x55,0x96,0x03,0x41,0x89,0x76,0x24}}}},
        {"ride disable latch", LatchAt, {0x41,0x80,0x8e,0x3a,0x01,0,0,0x20},{{"xbox",{0x41,0x80,0x8d,0x3a,0x01,0,0,0x20}}}},
        {"ride start", RideStartCall, {0x40,0x53,0x48,0x81,0xec,0x90,0,0,0,0x48,0x8b,0x05,0xa0,0xb5,0x78,0x02},
            {{"xbox",{0x40,0x53,0x48,0x81,0xec,0x90,0,0,0,0x48,0x8b,0x05,-1,-1,-1,-1}}}},
        {"ride start state stores", StartStoresAt, {0x89,0x83,0xe0,0x01,0,0,0x0f,0xb6,0x44,0x24,0x24,0x88,0x83,0x0a,0x01,0,0,0xb0,0x01,0xc6,0x83,0x0b,0x01,0,0,0}},
    };
#ifndef MUTANT_RIDEPROMPT_XBOX_BYTES
    return sites;
#else
    static const codepins::Table pinned=[]{auto t=sites;for(auto& p:t)p.builds.clear();return t;}();
    return pinned;
#endif
}

#ifdef _WIN32
namespace {
constexpr uint64_t RideAction = RideActionVtable, IconSlot = 0xf0, TrySlot = 8;
constexpr uint64_t IconFn = IconProviderCall, TryFn = RideStartCall;
constexpr size_t ActionFlags = 0x13a, ActionTarget = 0x1e0, ActionStart = 0x10a;
using Icon = void (*)(uint8_t*, int, uint8_t*);
using Try = bool (*)(uint8_t*);
Icon originalIcon = nullptr;
Try originalTry = nullptr;
uint64_t vtable = 0;

template<class T> T read(const uint8_t* p) {
    T value{};
    std::memcpy(&value, p, sizeof value);
    return value;
}
template<class T> void write(uint8_t* p, T value) {
    std::memcpy(p, &value, sizeof value);
}

void show(uint8_t* action, int slot, uint8_t* request) {
    const auto latch = action ? action[ActionFlags] & 0x20 : 0;
    originalIcon(action, slot, request);
    if (!action || !request || read<uint64_t>(action) != vtable) return;
    const auto actor = read<uint32_t>(request + RequestActor);
    if (!current.lift(slot, read<int32_t>(request), actor, mod::nowMs())) return;
    request[9] = 0;
    request[6] = 1;
    write<int32_t>(request + RequestStart, 0);
    if (!(read<float>(request + RequestReach) < 1e5f)) write<float>(request + RequestReach, 2.0f);
    action[ActionFlags] = uint8_t((action[ActionFlags] & ~0x20) | latch);
}
bool start(uint8_t* action) {
    if (!action || read<uint64_t>(action) != vtable) return originalTry(action);
    auto& diagnostics = current.diagnostics();
    ++diagnostics.starts;
    const auto target = read<uint32_t>(action + ActionTarget);
    const auto state = read<uint16_t>(action + ActionStart);
    const auto result = originalTry(action);
    if (result) ++diagnostics.startsAccepted;
    const auto actor = read<uint32_t>(action + ActionTarget);   // what the game's own start chose
    diagnostics.startActor.store(actor);
    if (!result) {
        diagnostics.startMismatch.store(int(current.why(actor, mod::nowMs())));
        return result;
    }
    if (!current.press(actor, mod::nowMs())) return result;
    write(action + ActionTarget, target);
    write(action + ActionStart, state);
    return false;
}
}

void install(discovery::Sampler& sampler) {
    static const codepins::Table& sites=pinTable();
    static codepins::Once pins;
    pins.require(sampler, sites, "Use Vehicle prompt");
    static codepatch::Group patch("ride prompt");
    if (patch.live()) return;
    vtable = sampler.base + RideAction;
    originalIcon = reinterpret_cast<Icon>(sampler.base + IconFn);
    originalTry = reinterpret_cast<Try>(sampler.base + TryFn);
    std::string why;
    if (!patch.apply({codepatch::slot("start", vtable + TrySlot, reinterpret_cast<uint64_t>(&start), sampler.base + TryFn),
                      codepatch::slot("icon", vtable + IconSlot, reinterpret_cast<uint64_t>(&show), sampler.base + IconFn)}, why))
        throw std::runtime_error(why);
}
#else
void install(discovery::Sampler&) { throw std::runtime_error("Use Vehicle prompt needs Windows"); }
#endif
}
