#pragma once
#include <atomic>
#include <cstdint>

namespace mod::discovery { class Sampler; }
namespace mod::rideprompt {
constexpr uint32_t NoActor = 0x1fffff;
constexpr uint64_t FreshMs = 150;
// Why an offer did or did not match an actor at a time. Diagnostics only: the hooks record it, nothing decides by it.
enum class Mismatch { None, NoOffer, InvalidActor, OtherActor, Stale };
const char* mismatchName(Mismatch);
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
