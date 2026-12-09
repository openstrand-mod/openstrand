#pragma once
// The pure rules of a hit on an enemy puppet that goes to the member's authority (docs/reference/features/enemies.md "Hits"): which of the game's
// handlers the hit is caught in (the OnHit stub is shared by 82 classes, so it is never the place), how a hit is deduped by its serial, and how a
// restrain (the rope) is applied as a tie gauge fill. The wire (enemyhit.h Hit, Ack, Say) and the DamageInfo apply (damageapply.h) exist; these are
// the rules between them that Stranded Together's combat code adds.
//
// Ported from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_combat.cpp the MULE hit detour and its serial dedupe, the
// restrain fill; native/mod/enemy_rules.hpp). The tie gauge layout is theirs and unverified here ("partner, unverified": game_offsets.md).
#include <algorithm>
#include <cstdint>
#include <deque>
#include <utility>
namespace mod::enemyrelay {
// ---- Where a hit is caught -------------------------------------------------------------------------------------------------------------
// The entity OnHit (0x142349a10) is a 24-byte stub that 82 classes share: a detour there would catch every entity. A hit is caught in the class's
// own handler. Only the MULE's is verified here: DSMuleDamageComponent::OnMsgDamage 0x2b020f0 (the thunk 0x2b2d250 calls it), which dedupes the
// serial, drops a hit while the immune bit is set and skips attack 0x180.
enum class Class : uint8_t { Mule, Other };
constexpr uint64_t SharedOnHit=0x2349a10,MuleHandler=0x2b020f0,MuleHandlerThunk=0x2b2d250;
constexpr uint64_t handlerFor(Class c){return c==Class::Mule?MuleHandler:0;}   // 0: no handler we have verified (never fall back to the stub)
// ---- The serial dedupe -----------------------------------------------------------------------------------------------------------------
// A hit carries the damage context's serial; the same serial seen again inside the window is a repeat (the game and the relay both deliver, or a
// resend arrives twice), whatever the attack.
inline constexpr uint64_t DedupeMs=300;
class SerialSeen {
public:
    // True when the hit is new (and now remembered); false for a repeat inside the window.
    bool fresh(uint32_t serial,uint64_t now){
        while(!q_.empty()&&now-q_.front().second>DedupeMs)q_.pop_front();
#ifndef MUTANT_RELAY_NO_DEDUPE
        for(const auto& e:q_)if(e.first==serial)return false;
#endif
        q_.emplace_back(serial,now);
        if(q_.size()>Max)q_.pop_front();
        return true;
    }
    size_t size() const {return q_.size();}
    static constexpr size_t Max=64;
private:
    std::deque<std::pair<uint32_t,uint64_t>> q_;
};
// ---- The restrain ------------------------------------------------------------------------------------------------------------------------
// The tie gauge of a MULE's damage component (+0x1f8, its maximum +0x1e8) fills as the rope holds him; at the maximum he is tied (actor +0xea4
// bit 21: enemies.h Asleep). A relayed restrain adds the amount to the authority's gauge, clamped to the maximum; a gauge that is not a finite
// number in [0, max], or a maximum that is not a finite positive number, is left alone. A gauge at the maximum that decays (+0x6d4) is refilled
// to the maximum so the next tick does not undo the tie.
// The damage component's offsets (static: the fill is `[c+0x1f8]=[c+0x1e8]` at 0x2b26584 in the update 0x2b26320, the decay 0x2b25bb0 reads +0x20c and +0x6d4).
constexpr uint64_t GaugeMax=0x1e8,GaugeValue=0x1f8,GaugeRate=0x20c,GaugeDecaysFull=0x6d4;
struct Gauge {float value=0,max=0;bool decaysFull=false;};
struct Fill {bool ok=false;float value=0;bool tied=false;};
inline Fill fill(const Gauge& g,float amount){
    Fill f;
    if(!(g.max>0)||g.max>1e6f||!(g.value>=0)||g.value>g.max*1.001f||!(amount>0)||amount>1e6f)return f;
#ifndef MUTANT_RELAY_NO_CLAMP
    f.value=std::min(g.max,g.value+amount);
#else
    f.value=g.value+amount;
#endif
    f.tied=f.value>=g.max;
    f.ok=true;
    return f;
}
// What a tied MULE needs besides the gauge: nothing when the game's own tie logic runs (a gauge at the maximum is read by the game), the gauge
// held at the maximum when it decays.
inline bool holdFull(const Gauge& g,const Fill& f){
#ifndef MUTANT_RELAY_NO_HOLD
    return f.ok&&f.tied&&g.decaysFull;
#else
    return false;
#endif
}
}
