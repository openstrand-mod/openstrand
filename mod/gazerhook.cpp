#include "gazerhook.h"
#include "image.h"
#include <cmath>
#include <cstring>
#include <mutex>
#include <stdexcept>

namespace mod::gazerhook {

KillGuardResult killGuard(int32_t lod, float health, float prevHealth, uint32_t flags, bool allowRealized) {
#ifndef MUTANT_GAZERHOOK_GUARD_ALLOWS_INFINITY
    if (!std::isfinite(health) || !std::isfinite(prevHealth)) return KillGuardResult::BadHealth;
#endif
#ifndef MUTANT_GAZERHOOK_GUARD_ALLOWS_REALIZED
    if (lod == 0 && !allowRealized) return KillGuardResult::Realized;
#else
    (void)lod;
    (void)allowRealized;
#endif
#ifndef MUTANT_GAZERHOOK_GUARD_ALLOWS_DEAD_FLAG
    if ((flags & 8u) != 0) return KillGuardResult::AlreadyFlagged;
#else
    (void)flags;
#endif
    if (!(health > 0.0f) || !(prevHealth > 0.0f)) return KillGuardResult::AlreadyDead;
    return KillGuardResult::Ok;
}

bool isDeathEdge(float prevBefore, float healthAfter) {
#ifdef MUTANT_GAZERHOOK_EDGE_NAN
    return prevBefore > 0.0f && !(healthAfter > 0.0f);
#elif defined(MUTANT_GAZERHOOK_EDGE_ALREADY_DEAD)
    return !(healthAfter > 0.0f) && std::isfinite(healthAfter);
#elif defined(MUTANT_GAZERHOOK_EDGE_INFINITY)
    return prevBefore > 0.0f && !(healthAfter > 0.0f) && !std::isnan(prevBefore) && !std::isnan(healthAfter);
#else
    return std::isfinite(prevBefore) && std::isfinite(healthAfter) && prevBefore > 0.0f && !(healthAfter > 0.0f);
#endif
}

ResolvedKill resolveKillWrite(uint32_t actorId, uint32_t requestedReason, uint32_t requestedKiller) {
    ResolvedKill out;
    out.reason = requestedReason ? requestedReason : KillReasonRainGone;
#ifdef MUTANT_GAZERHOOK_KILLER_ZERO_FALLBACK
    out.killer = requestedKiller ? requestedKiller : actorId;
#else
    out.killer = (requestedKiller == KillerZero) ? 0u : (requestedKiller ? requestedKiller : actorId);
#endif
    return out;
}

bool ArmTable::arm(const ArmRequest& req) {
    if (req.actor == 0 || !validActorId(req.expectedId)) return false;
    for (auto& s : slots_) {
        if (s.actor == req.actor) {
            s = req;
            return true;
        }
    }
    for (auto& s : slots_) {
        if (s.actor == 0) {
            s = req;
            return true;
        }
    }
    return false;
}

bool ArmTable::take(uint64_t actor, ArmRequest& out) {
    if (actor == 0) return false;
    for (auto& s : slots_) {
        if (s.actor == actor) {
            out = s;
            s = ArmRequest{};
            return validActorId(out.expectedId);
        }
    }
    return false;
}

void ArmTable::clear() {
    for (auto& s : slots_) s = ArmRequest{};
}

size_t ArmTable::pending() const {
    size_t n = 0;
    for (const auto& s : slots_)
        if (s.actor != 0) ++n;
    return n;
}

ApplyOutcome applyArmedKill(const ArmRequest& req, GazerState& st) {
    if (req.actor == 0 || !validActorId(req.expectedId)) return {ApplyStatus::InvalidId, KillGuardResult::Ok};
#ifndef MUTANT_GAZERHOOK_STALE_ID_IGNORED
    if (st.id != req.expectedId) return {ApplyStatus::StaleId, KillGuardResult::Ok};
#endif
    const auto g = killGuard(st.lod, st.health, st.prevHealth, st.flags, req.allowRealized);
    if (g != KillGuardResult::Ok) return {ApplyStatus::Refused, g};
    const auto w = resolveKillWrite(st.id, req.reason, req.killer);
    st.reason = w.reason;
    st.killer = w.killer;
    st.health = 0.0f;
    st.flags |= 8u;
    return {ApplyStatus::Applied, KillGuardResult::Ok};
}

detour::Spec spec() {
    return {
        "gazer_update",
        UpdateRva,
        codepatch::Jump::Ind14,
#ifdef MUTANT_GAZERHOOK_TRAMPOLINE_SHORT
        {0x41, 0x56, 0x48, 0x81, 0xec, 0xc0, 0x01, 0x00, 0x00},  // only 9 bytes: too short for Ind14
#else
        {0x41, 0x56, 0x48, 0x81, 0xec, 0xc0, 0x01, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0xbc, 0x24, 0x80, 0x01, 0x00, 0x00},
#endif
        // Xbox: a bigger frame and xmm13 saved; the same three whole instructions, none relative
        {{"xbox", {0x41, 0x56, 0x48, 0x81, 0xec, 0x20, 0x02, 0x00, 0x00, 0xc5, 0x78, 0x29, 0xac, 0x24, 0x80, 0x01, 0x00, 0x00}}},
    };
}

// The Xbox build keeps the gazer's fields (+0xcc reason, +0xd0 killer, +0x180 health, +0x1b4 flags, +0x2b0 death
// threshold); its update holds them in other registers, and its gameplay check reads its manager from the slot itself.
codepins::Table pins() {
    return {
        {"gazer_update", UpdateRva,
         {0x41, 0x56, 0x48, 0x81, 0xec, 0xc0, 0x01, 0x00, 0x00, 0xc5, 0xf8, 0x29, 0xbc, 0x24, 0x80, 0x01, 0x00, 0x00},
         {{"xbox", {0x41, 0x56, 0x48, 0x81, 0xec, 0x20, 0x02, 0x00, 0x00, 0xc5, 0x78, 0x29, 0xac, 0x24, 0x80, 0x01, 0x00, 0x00}}}},
        {"gazer_own_kill", 0x29957c8,
         {0x41, 0xc7, 0x86, 0xcc, 0x00, 0x00, 0x00, 0x87, 0x21, 0x32, 0x01, 0x41, 0x8b, 0x46, 0x08, 0x41, 0x89, 0x86},
         {{"xbox", {0x41, 0xc7, 0x86, 0xcc, 0x00, 0x00, 0x00, 0x87, 0x21, 0x32, 0x01, 0x41, 0x83, 0xc9, 0x08, 0x41, 0x8b, 0x46}}}},
        {"gazer_death_edge", 0x2995d04,
         {0xc4, 0x41, 0x78, 0x2f, 0x86, 0xb0, 0x02, 0x00, 0x00, 0x48, 0x8d, 0x35, -1, -1, -1, -1, 0x0f, 0x83},
         {{"xbox", {0xc4, 0x41, 0x78, 0x2f, 0x8e, 0xb0, 0x02, 0x00, 0x00, 0x4c, 0x8d, 0x3d, -1, -1, -1, -1, 0x0f, 0x83}}}},
        {"bt_gameplay_allowed", 0x299c1a0,
         {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x05, 0xdb, 0xac, 0x25, 0x05, 0x48, 0x8b, 0x48, 0x08, 0x48},
         {{"xbox", {0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x05, 0x75, 0xd6, 0x9f, 0x02, 0x48, 0xb9, 0x7b, 0xdf, 0xed, 0x6f, 0x64}}}},
    };
}

std::string verify(const discovery::Sampler& s) {
#ifdef MUTANT_GAZERHOOK_PINS_UNCHECKED
    (void)s;
    return "";
#else
    return codepins::check(s, pins());
#endif
}

bool installOn(codepatch::Group& group, codepatch::Memory& memory, codepatch::Arena& arena, mod::ImageBase base,
               uint64_t hook, uint64_t& entry, std::string& why) {
    return detour::install(group, memory, arena, base, spec(), hook, entry, why);
}

namespace {
std::atomic<bool> g_hooked{false};
std::atomic<uint64_t> g_calls{0};
std::atomic<uint64_t> g_world{0};
Activity<32> g_activity;
}  // namespace

bool observing() { return g_hooked.load(std::memory_order_acquire); }
uint64_t calls() { return g_calls.load(std::memory_order_relaxed); }
unsigned lost() { return g_activity.lost(); }
uint64_t epoch() { return g_activity.epoch(); }
size_t pendingArms() { return g_activity.pendingArms(); }

bool armKill(const ArmRequest& req) {
#ifndef MUTANT_GAZERHOOK_KILL_PATH
    if (!KillPathEnabled) return false;   // +0x24 meaning, write sequence and authority are unresolved
#endif
    return g_activity.arm(req);
}

bool record(const DeathEvent& e) { return g_activity.record(e); }

std::vector<DeathEvent> drain() { return g_activity.drain(); }

void worldChange() { g_activity.worldChange(); }

void worldMarker(uint64_t manager) {
    if (manager == 0) return;
    const uint64_t previous = g_world.exchange(manager, std::memory_order_acq_rel);
    if (previous != 0 && previous != manager) g_activity.worldChange();
}

#ifdef _WIN32
namespace {
using UpdateFn = void (*)(void*, float, uint64_t, uint64_t);
uint64_t g_trampoline = 0;
codepatch::Group g_group("gazerhook");

void gazerDetour(void* self, float dt, uint64_t r8, uint64_t r9) {
    const auto orig = reinterpret_cast<UpdateFn>(g_trampoline);
    const uint64_t me = reinterpret_cast<uint64_t>(self);
    if (me == 0) {
        orig(self, dt, r8, r9);
        return;
    }
    g_calls.fetch_add(1, std::memory_order_relaxed);

    // Observation only: read the health before and after the game's own update, record the edge, write nothing.
    const float prevBefore = *reinterpret_cast<const float*>(me + game::DSGazerGameActor::PrevLife);
    orig(self, dt, r8, r9);
    const float healthAfter = *reinterpret_cast<const float*>(me + game::DSGazerGameActor::Life);
    if (!isDeathEdge(prevBefore, healthAfter)) return;

    DeathEvent e;
    e.id = *reinterpret_cast<const uint32_t*>(me + game::DSGazerGameActor::Id);
    e.reason = *reinterpret_cast<const uint32_t*>(me + game::DSGazerGameActor::Cause);
    e.killer = *reinterpret_cast<const uint32_t*>(me + game::DSGazerGameActor::Killer);
    e.flags = *reinterpret_cast<const uint32_t*>(me + game::DSGazerGameActor::Flags);
    e.edge = true;
    const auto* p = reinterpret_cast<const double*>(me + game::GameActor::Place);
    e.pos = {p[0], p[1], p[2]};
    g_activity.record(e);   // also refuses an unset/NoActor id
}
}  // namespace

void install(discovery::Sampler& s) {
    if (g_hooked.load()) return;
    if (auto why = verify(s); !why.empty()) throw std::runtime_error(why);
    std::string why;
    uint64_t entry = 0;
    if (!installOn(g_group, codepatch::process(), codepatch::arena(), s.base,
                   reinterpret_cast<uint64_t>(&gazerDetour), entry, why))
        throw std::runtime_error(why);
    g_trampoline = entry;
    g_hooked.store(true);
}

void uninstall() {
    g_activity.worldChange();   // queued events and arm requests go first; an in-flight hook's event is dropped by epoch
    if (!g_hooked.exchange(false)) return;
    std::string why;
    g_group.restore(why);
}
#else
void install(discovery::Sampler&) { throw std::runtime_error("gazerhook requires Windows"); }
void uninstall() { g_activity.worldChange(); }
#endif

}  // namespace mod::gazerhook
