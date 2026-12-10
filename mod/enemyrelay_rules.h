#pragma once
// The pure rules of a hit on an enemy puppet that goes to the member's authority (docs/reference/features/enemies.md "Hits"): which of the game's
// handlers the hit is caught in (the OnHit stub is shared by 82 classes, so it is never the place), how a hit is deduped by its serial, and how a
// restrain (the rope) is applied as a tie gauge fill. The wire (enemyhit.h Hit, Ack, Say) and the DamageInfo apply (damageapply.h) exist; these are
// the rules between them that Stranded Together's combat code adds.
//
// Ported from Stranded Together (TrollTaylor, pinned commit 937adbe: native/mod/enemy_combat.cpp the MULE hit detour and its serial dedupe, the
// restrain fill; native/mod/enemy_rules.hpp). The tie gauge layout is theirs and unverified here ("partner, unverified": game_offsets.md).
#include <algorithm>
#include <array>
#include <atomic>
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
// ---- Synthetic serials, attack guards and stale bounds ---------------------------------------------------------------------------------
// Every DamageInfo hit the mod synthesizes carries a distinct top-byte prefix so it never collides with another path: 0x5A test, 0x5B boss
// (damageapply::SerialPrefix), 0x5C MULE hit apply, 0x5D reserved. The prefix alone is not an echo test: the game's own attack-event id is a
// process-local value with no established range, so a genuine record may share a prefix. Echo suppression uses the exact serials the apply
// notes below (EchoSerials); damageapply::Ops::noteSynthetic is called with each serial before the DamageInfo's OnHit, so a record the game
// builds synchronously from our own hit is recognized by value, not by prefix.
constexpr uint32_t SerialPrefixTest=0x5a000000u,SerialPrefixBoss=0x5b000000u,SerialPrefixMule=0x5c000000u,SerialPrefixMuleAlt=0x5d000000u;
constexpr uint32_t StaleHitMaxMs=3000;
constexpr uint64_t RestrainHoldMaxMs=15000;
// Which prefixes stamp a mod-synthesized serial (used to keep a synthesized dedupe key out of that namespace; not an echo test).
inline constexpr bool isSyntheticPrefix(uint32_t serial){
#ifndef MUTANT_RELAY_NO_SYNTHETIC
    const uint32_t hi=serial&0xff000000u;
    return hi==SerialPrefixTest||hi==SerialPrefixBoss||hi==SerialPrefixMule||hi==SerialPrefixMuleAlt;
#else
    (void)serial;return false;
#endif
}
// The exact serials this process's DamageInfo applies have stamped (a short ring). One writer (the game thread) and any number
// of readers (the capture wraps): one atomic slot per serial, so a reader sees a serial or does not. Membership in this short ring
// is the echo test; the apply notes each serial immediately before OnHit, so the record the game builds from our own hit is inside it.
class EchoSerials {
public:
    static constexpr size_t Max=32;
    EchoSerials(){for(auto& s:s_)s.store(0,std::memory_order_relaxed);}
    void note(uint32_t serial){
#ifndef MUTANT_RELAY_NO_SYNTHETIC
        if(serial)s_[next_.fetch_add(1,std::memory_order_relaxed)%Max].store(serial,std::memory_order_release);
#else
        (void)serial;
#endif
    }
    bool heard(uint32_t serial) const {
#ifndef MUTANT_RELAY_NO_SYNTHETIC
        if(!serial)return false;
        for(const auto& s:s_)if(s.load(std::memory_order_acquire)==serial)return true;
        return false;
#else
        (void)serial;return false;
#endif
    }
    void clear(){for(auto& s:s_)s.store(0,std::memory_order_relaxed);}
private:
    std::array<std::atomic<uint32_t>,Max> s_{};std::atomic<size_t> next_{0};
};
// Strand and bola attacks that restrain a MULE (research/mule-hits.md): these travel with FlagTied and use the tie gauge rather than
// DamageInfo replay (bola 0x1e, 0x1f, 0x102, 0x103; strand 0x15c, 0x15d, 0x17d).
inline constexpr bool isRestrainAttack(uint16_t attackId){
    return attackId==0x1e||attackId==0x1f||attackId==0x102||attackId==0x103||attackId==0x15c||attackId==0x15d||attackId==0x17d;
}
inline constexpr bool isVehicleAttack(uint16_t attackId){return attackId>=0x157&&attackId<=0x15b;}
// Attacks a MULE may take through the game's DamageInfo OnHit path (damageapply.h): enumerated in 0x01..0x18c, never 0x180 (skipped by
// DSMuleDamageComponent::OnMsgDamage), and never vehicle, bola or strand attacks (which need attacker vehicle/projectile/rope state).
inline constexpr bool damageApplyAttackOk(uint16_t attackId){
    if(attackId<1||attackId>0x18c||attackId==0x180)return false;
    if(attackId>0x73&&attackId<0x101)return false;
#ifndef MUTANT_RELAY_UNSAFE_ATTACK
    if(isVehicleAttack(attackId)||isRestrainAttack(attackId))return false;
#endif
    return true;
}
// ---- The serial dedupe -----------------------------------------------------------------------------------------------------------------
// A hit carries the damage context's serial; the same serial seen again inside the window is a repeat (the game and the relay both deliver, or a
// resend arrives twice), whatever the attack.
inline constexpr uint64_t DedupeMs=300;
class SerialSeen {
public:
    // True when the hit is new (and now remembered); false for a repeat inside the window.
    bool fresh(uint32_t serial,uint64_t now){
        while(!q_.empty()&&(now<q_.front().second||now-q_.front().second>DedupeMs))q_.pop_front();
#ifndef MUTANT_RELAY_NO_DEDUPE
        for(const auto& e:q_)if(e.first==serial)return false;
#endif
        q_.emplace_back(serial,now);
        if(q_.size()>Max)q_.pop_front();
        return true;
    }
    void clear(){q_.clear();}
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
