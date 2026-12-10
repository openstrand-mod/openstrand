#include "rideprompt.h"
#include "codepatch.h"
#include "codepins.h"
#include "providers.h"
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
    static const codepins::Table sites{
        {"ride icon provider", IconFn, {0x40,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0xb8,0xb0,0xc9,0x04,0x00,0xe8}},
        {"ride icon and crossed-out byte", 0x279e693, {0xc6,0x46,0x09,0x01,0xc7,0x06,0x05,0x00,0x00,0x00,0x40,0x38,0x7e,0x09,0x74,0x06}},
        {"ride icon's target and reason", 0x279e6ec, {0x89,0x86,0x88,0,0,0,0x89,0x9e,0x98,0,0,0,0xc7,0x46,0x20,0x74,0x55,0x96,0x03,0x44,0x89,0x66,0x24}},
        {"ride disable latch", 0x279e9a5, {0x41,0x80,0x8e,0x3a,0x01,0,0,0x20}},
        {"ride start", TryFn, {0x40,0x53,0x48,0x81,0xec,0x90,0,0,0,0x48,0x8b,0x05,0xa0,0xb5,0x78,0x02}},
        {"ride start state stores", 0x27d5b97, {0x89,0x83,0xe0,0x01,0,0,0x0f,0xb6,0x44,0x24,0x24,0x88,0x83,0x0a,0x01,0,0,0xb0,0x01,0xc6,0x83,0x0b,0x01,0,0,0}},
    };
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
