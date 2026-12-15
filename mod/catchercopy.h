#pragma once
// One boss entity for the story catcher, the whale and the titan (kinds 110 to 112): only the owner's runs its AI. In a visitor's game the
// visitor's own catcher is put to sleep (what MsgSleepAIIndividual's handler calls on its AI, mule_goal.h) and placed
// every tick at the owner's catcher (the entity's and the actor's transform setters, as btprobe's place), so every player
// sees one catcher where it is in the owner's game. Asleep it cannot catch the visitor (live 2026-12-07, H4: harmless for
// 120 s at 2 m; awake, the same copy voided out its Sam in about 40 s). It is woken again when the visit ends, when the
// owner's frames stop, and before the finishing hit of a defeat; a hand-off then runs the AI in the new owner's game from
// where the copy stood (the boss runs in the game of the Sam it is nearest, storyboss.h).
//
// The rules are the Copy engine below (game-free, tested over fake Ops); the native Ops are the game's calls (Windows).
#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace mod::catchercopy {
// This game's own catcher, as the game has it now.
struct View {
    bool realized=false;               // the entity, its actor and its AI read
    bool aiKnown=false;uint8_t aiState=0;   // the AI's state byte: 0 running, else asleep (the sleep call sets it)
    std::array<double,3> pos{};        // core axes (game x, game z, game y)
    float yaw=0;                       // radians
};
struct Ops {
    std::function<View()> view;
    std::function<bool()> sleep,wake;
    std::function<bool(const std::array<double,3>& pos,float yaw)> place;
};
// The newest frame of the owner's catcher.
struct Frame {
    bool have=false;
    std::array<double,3> pos{};
    float yaw=0;
    std::array<float,3> vel{};         // m/s, core axes
    double ageMs=-1;
};
struct Counters {uint64_t sleeps=0,resleeps=0,wakes=0,places=0,lost=0,tooFar=0,notOurs=0;};

constexpr double FreshMs=500.0;        // a copy starts only on a frame this young
constexpr double LostMs=3000.0;        // a copy with no frame for this long is woken: its own AI takes over
constexpr double EntryMaxDistM=250.0;  // the owner's catcher within this of the copy at the start (else it is not the same catcher)
constexpr double LeadMaxMs=500.0;      // the owner's place is led by its velocity for at most this
constexpr double StillM=0.05,StillDeg=3.0;   // closer than this, the copy is left where it is
// A catcher put to sleep before it rose is never drawn (live 2026-12-15, a BT-area fight's copy: the entity spawns with 23
// components, grows to about 43 some 3 s later as it rises, stands until about 11 s, then hunts; put to sleep at once it kept
// 23 and was invisible). The copy starts RiseMs after this game's catcher was first seen, or once it moved RiseMovedM (a
// catcher already up: the story catcher after its cutscene).
constexpr double RiseMs=12000.0,RiseMovedM=2.0;

// The catcher's skeleton in every game (step 2 of one catcher entity): the owner's catcher's pose goes out on the enemy
// pose stream (enemypose.h) and each visitor's asleep copy shows it (the game keeps posing an asleep catcher every frame,
// and a pose written onto it reaches the model: live 2026-12-15, 133 joints, the MULE's SkinnedModel). Its key in that
// stream is the same in every game for one owner and one catcher, another for another owner (a stream from anyone but
// the owner is refused), 1..2^52-1.
inline uint64_t poseKey(uint64_t owner,uint64_t catcherKey){
#ifndef MUTANT_CATCHERCOPY_POSEKEY_OWNERLESS
    uint64_t x=owner*0x9E3779B97F4A7C15ull^(catcherKey+0x632BE59BD9B4E019ull);
#else
    uint64_t x=catcherKey+0x632BE59BD9B4E019ull;(void)owner;
#endif
    x^=x>>30;x*=0xBF58476D1CE4E5B9ull;x^=x>>27;x*=0x94D049BB133111EBull;x^=x>>31;
    x&=(uint64_t(1)<<52)-1;return x?x:1;}
constexpr uint64_t StoryCatcherKey=110;   // the story catcher's catcher key (one a fight)

class Copy {
public:
    Copy(Ops,std::function<void(const std::string&)> log);
    // One tick: following = this game visits a shared catcher fight and the owner's frames carry its catcher's place.
    void step(const Frame&,double now,bool following);
    // The visit ended (the owner's defeat, a hand-off to this game, the fight gone): wake the catcher this copy put to sleep.
    void leave(const char* why);
    bool asleep() const {return slept_;}   // this copy put this game's catcher to sleep and keeps it at the owner's
    const Counters& counters() const {return counters_;}
private:
    void wake(const char* why);
    Ops ops_;std::function<void(const std::string&)> log_;
    bool slept_=false,toldFar_=false,toldNotOurs_=false;Counters counters_;
    bool seen_=false,risen_=false;double seenAt_=0;std::array<double,3> seenPos_{};   // this game's catcher first seen: when, where
};
}
