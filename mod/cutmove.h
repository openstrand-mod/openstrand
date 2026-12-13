// The safety net of the move a cutscene follow makes (cutfollow.h Act::Pull, docs/reference/features/cutscene-follow.md "The move's safety net").
// A move to a friend's cutscene is the game's own teleport with ground placement (mode 2: a probe of 2 m up and down; it does not stream the
// ground in) to a spot beside the leader's. This is the rule that watches it, game-free (the glue reads Sam and calls it every tick):
//   - for CheckMs after the move: Sam more than FallM below the spot, or the game says he is down (died, fainted, game over): he fell or is
//     stuck. The first time he is put at the leader's exact point (Retry); the second time, or when the exact point is where he fell, back where
//     he was before (Undo).
//   - the cutscene did not begin within its window (cutfollow.h: the follow let go of it): back where he was before (Undo), only while he is
//     still where the move put him (a player who walked on is left alone).
// Both are settings (cutscene_move_undo; the ground placement itself is cutscene_move_ground). Axes are the game's (z up).
#pragma once
#include <array>
#include <string>
namespace mod::cutmove {
constexpr double FallM=3,CheckMs=6000,StayM=25,WatchMaxMs=60000;
struct Probe {
    bool readable=false;std::array<double,3> pos{};
    bool down=false;          // the game's state flags say Sam died, fainted or the game is over
    bool areaChanged=false;   // the area is not the one the move was made in (a load or an area change took Sam)
};
struct Out {
    enum Kind {Wait,Retry,Undo} kind=Wait;
    std::string why;std::array<double,3> to{};
};
class Move {
public:
    // Right after the move: where Sam was, the spot he was put at, and the leader's exact point (the retry's spot).
    void begin(double now,const std::array<double,3>& before,const std::array<double,3>& spot,const std::array<double,3>& exact,bool undo);
    // Every tick. Wait until something is wrong; then once Retry (the exact point), then Undo.
    Out step(double now,const Probe&);
    // The follow let go of the cutscene without it beginning here.
    Out neverBegan(double now,const Probe&);
    // The cutscene began here: the check for it is over (the fall check runs on).
    void began() {began_=true;}
    // The glue made the move the last Out asked for.
    void moved(double now);
    bool active() const {return on_;}
    unsigned retries() const {return retries_;}
    unsigned undone() const {return undone_;}
private:
    bool on_=false,undo_=true,began_=false,retried_=false;
    double at_=0;std::array<double,3> before_{},spot_{},exact_{};unsigned retries_=0,undone_=0;
    Out fail(const std::string& why,const Probe&);
};
}
