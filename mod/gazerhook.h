#pragma once
// Gazer update detour on DSGazerGameActor::vfunc_28 (0x2995210, vtable slot 0x3da5848): opt-in, observation-only
// death-edge recording (Stranded Together A7).
//
// The detour steals the first 18 position-independent bytes of 0x2995210 into a trampoline. It reads only: before the
// original update it notes prevHealth (+0x2b0), after it detects the death edge (prevHealth > 0 before, health +0x180
// <= 0 after, both finite) and records a DeathEvent (id, cause, killer, flags, place) in a lock-free ring for the game
// thread to drain. It writes no game object.
//
// The credited-kill write path stays OFF: the meaning of the actor's +0x24 field is unresolved (the gazer hunting
// state documented by btareas.h versus a LOD), and neither the exact write sequence nor the authority to apply a kill
// is proven. KillPathEnabled is false, so armKill() refuses; the pure kill helpers remain for tests only.
//
// Lifecycle: install() is opt-in (report lab `gazerwatch 1`) and verifies the pins first; uninstall() restores the code
// and worldMarker()/worldChange() drop queued events and arm requests when the world changes. drain() returns only
// events of the current epoch, so a raw actor address is never retained across a load.
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/bt_world.cpp, bt_world.hpp, bt_rules.hpp.
#include "bt_layout.h"
#include "codepatch.h"
#include "codepins.h"
#include "detour.h"
#include "discovery.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace mod::gazerhook {

constexpr uint64_t UpdateRva = game::DSGazerGameActor::UpdateRva;  // 0x2995210
constexpr uint32_t KillReasonRainGone = game::GazerCause::Second;  // 0x01322187
constexpr uint32_t KillReasonLook = 0x5414860du;
constexpr uint32_t KillerZero = 0xffffffffu;  // sentinel: write 0 to +0xd0 instead of gazer's own id
constexpr size_t MaxArmSlots = 8;

// The credited-kill write path is deliberately unavailable until the actor state at +0x24, the write sequence and the
// authority are resolved; the mutant proves the tests notice if it is switched on.
#ifdef MUTANT_GAZERHOOK_KILL_PATH
constexpr bool KillPathEnabled = true;
#else
constexpr bool KillPathEnabled = false;
#endif

enum class KillGuardResult : uint8_t { Ok = 0, Realized = 1, AlreadyDead = 2, AlreadyFlagged = 3, BadHealth = 4 };
enum class ApplyStatus : uint8_t { NotArmed = 0, Applied = 1, Refused = 2, StaleId = 3, Fault = 4, InvalidId = 5 };

// A game actor id: 0 (unset) and the game's NoActor sentinel name no actor and are refused.
inline bool validActorId(uint32_t id) {
#ifdef MUTANT_GAZERHOOK_ID_UNCHECKED
    (void)id;
    return true;
#else
    return id != 0u && id != mod::game::GameActor::NoActor;
#endif
}

// Pure kill guard: refuses realized bodies (lod == 0) unless allowRealized is set, dead/non-finite health, or dead flag (bit 3).
KillGuardResult killGuard(int32_t lod, float health, float prevHealth, uint32_t flags, bool allowRealized);

// Pure death-edge detector across one update call: only a finite positive prev health to a finite <= 0 health is an edge.
bool isDeathEdge(float prevBefore, float healthAfter);

// Resolve the reason (+0xcc) and killer (+0xd0) written on an armed kill.
struct ResolvedKill {
    uint32_t reason = 0;
    uint32_t killer = 0;
};
ResolvedKill resolveKillWrite(uint32_t actorId, uint32_t requestedReason, uint32_t requestedKiller);

struct DeathEvent {
    uint64_t epoch = 0;   // the world epoch it was recorded in; drain() drops every other epoch
    uint32_t id = 0;
    uint32_t reason = 0;
    uint32_t killer = 0;
    uint32_t flags = 0;
    bool edge = false;
    ApplyStatus applied = ApplyStatus::NotArmed;
    KillGuardResult guard = KillGuardResult::Ok;
    uint8_t tag = 0;
    std::array<double, 3> pos{};
};

// Bounded multi-producer, single-consumer lock-free ring (Vyukov).
template <size_t N>
class Ring {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");
    struct Cell {
        std::atomic<unsigned> seq;
        DeathEvent e;
    };
    Cell cells_[N];
    std::atomic<unsigned> enq_{0};
    unsigned deq_ = 0;
    std::atomic<unsigned> lost_{0};

public:
    Ring() {
        for (size_t i = 0; i < N; ++i) cells_[i].seq.store(unsigned(i), std::memory_order_relaxed);
    }
    bool push(const DeathEvent& e) noexcept {
        unsigned pos = enq_.load(std::memory_order_relaxed);
        for (;;) {
            Cell& c = cells_[pos % N];
            const int dif = int(c.seq.load(std::memory_order_acquire) - pos);
            if (dif == 0) {
                if (enq_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    c.e = e;
                    c.seq.store(pos + 1, std::memory_order_release);
                    return true;
                }
            } else if (dif < 0) {
#ifndef MUTANT_GAZERHOOK_RING_LOSS_UNCOUNTED
                lost_.fetch_add(1, std::memory_order_relaxed);
#endif
                return false;
            } else {
                pos = enq_.load(std::memory_order_relaxed);
            }
        }
    }
    bool pop(DeathEvent& out) noexcept {
        Cell& c = cells_[deq_ % N];
        if (int(c.seq.load(std::memory_order_acquire) - (deq_ + 1)) != 0) return false;
        out = c.e;
        c.seq.store(deq_ + unsigned(N), std::memory_order_release);
        ++deq_;
        return true;
    }
    unsigned lost() const noexcept { return lost_.load(std::memory_order_relaxed); }
};

// Armed-kill slot table (pure, testable without Windows). `actor` is only a transient key (the address the update
// detour would match); worldChange()/uninstall() clear every slot, and the kill path itself stays disabled.
struct ArmRequest {
    uint64_t actor = 0;
    uint32_t expectedId = 0;
    uint32_t reason = 0;
    uint32_t killer = 0;
    bool allowRealized = false;
    uint8_t tag = 0;
};

class ArmTable {
public:
    bool arm(const ArmRequest& req);
    bool take(uint64_t actor, ArmRequest& out);
    void clear();
    size_t pending() const;

private:
    std::array<ArmRequest, MaxArmSlots> slots_{};
};

// The observation state: arm slots, the death-event ring and the world epoch. Portable, so the tests drive it directly;
// the process API below is one instance. record() refuses an invalid id and stamps the current epoch; worldChange()
// bumps the epoch and clears the arm slots, so no queued event or arm request outlives a disable or a load. drain() is
// the one consumer (game thread) and returns current-epoch events only; a stale event is popped and dropped.
template <size_t N>
class Activity {
public:
    bool arm(const ArmRequest& req) {
        std::lock_guard<std::mutex> lk(mu_);
        return arms_.arm(req);
    }
    bool take(uint64_t actor, ArmRequest& out) {
        std::lock_guard<std::mutex> lk(mu_);
        return arms_.take(actor, out);
    }
    size_t pendingArms() const {
        std::lock_guard<std::mutex> lk(mu_);
        return arms_.pending();
    }
    void worldChange() {
        epoch_.fetch_add(1, std::memory_order_acq_rel);
#ifndef MUTANT_GAZERHOOK_WORLD_CHANGE_KEEPS_ARMS
        std::lock_guard<std::mutex> lk(mu_);
        arms_.clear();
#endif
    }
    bool record(const DeathEvent& e) {
        if (!validActorId(e.id)) return false;
        DeathEvent copy = e;
        copy.epoch = epoch_.load(std::memory_order_acquire);
        return ring_.push(copy);
    }
    std::vector<DeathEvent> drain() {
        const uint64_t now = epoch_.load(std::memory_order_acquire);
        std::vector<DeathEvent> out;
        DeathEvent e;
        while (ring_.pop(e)) {
#ifndef MUTANT_GAZERHOOK_EPOCH_KEEPS_STALE
            if (e.epoch != now) continue;
#endif
            out.push_back(e);
        }
        return out;
    }
    uint64_t epoch() const { return epoch_.load(std::memory_order_acquire); }
    unsigned lost() const { return ring_.lost(); }

private:
    mutable std::mutex mu_;
    ArmTable arms_;
    Ring<N> ring_;
    std::atomic<uint64_t> epoch_{1};
};

// Pure evaluation of an armed kill against a gazer's current state (tests only while the kill path is off).
struct GazerState {
    uint32_t id = 0;
    int32_t lod = 1;
    float health = 100.0f;
    float prevHealth = 100.0f;
    uint32_t flags = 0;
    uint32_t reason = 0;
    uint32_t killer = 0;
};

struct ApplyOutcome {
    ApplyStatus status = ApplyStatus::NotArmed;
    KillGuardResult guard = KillGuardResult::Ok;
};
ApplyOutcome applyArmedKill(const ArmRequest& req, GazerState& st);

// Detour spec & code pins for build 13300582.
detour::Spec spec();
codepins::Table pins();
std::string verify(const discovery::Sampler&);
bool installOn(codepatch::Group& group, codepatch::Memory& memory, codepatch::Arena& arena, mod::ImageBase base,
               uint64_t hook, uint64_t& entry, std::string& why);

// Process-wide hook control (Windows installs the inline detour; non-Windows throws on install). install() is opt-in,
// called on the game thread, and refuses unless the pins match. It is observation only: no game object is written.
void install(discovery::Sampler&);
void uninstall();                         // the code back, then the queued events and arm requests dropped
bool observing();
void worldMarker(uint64_t manager);       // game thread: a changed non-zero world marker (the gazer manager) is a load
void worldChange();                       // game thread: bump the epoch, drop queued events and arm requests
bool record(const DeathEvent&);           // the detour's push; false for an invalid id or a full ring
std::vector<DeathEvent> drain();          // game thread: current-epoch events, oldest first
uint64_t epoch();
uint64_t calls();
unsigned lost();
size_t pendingArms();
bool armKill(const ArmRequest& req);      // refused while KillPathEnabled is false

}  // namespace mod::gazerhook
