#pragma once
// Coming back after a lethal hit in a points match (jobs.h Objective::back; docs/reference/features/jobs.md, "Points matches").
// The game's own way back leads through the Seam and took 115 s in a live match (jm8). While a match with `back` runs, the porter
// holds the game's NEVER_DEAD flag (godmode.h: its blood setter then stops at 1), so a lethal hit leaves him at the floor and the
// death never starts. Blood at the floor is the knock-out: his blood is filled, he stands at the start again and is kept there,
// unhurt, for `seconds`; until then he scores nothing and holds no zone (jobs::Sample::out). Not covered: a death that asks for
// its own ending without blood (a catcher's catch, a voidout): that goes the game's way.
// Pure: what to do, from what is seen; mod_runtime_flycam.cpp tickJobBack reads and writes, on the game thread.
#include "godmode.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
namespace mod::comeback {
constexpr float FloorBlood=1.5f;               // NEVER_DEAD keeps 1.0
constexpr double StayMetres=5,StartReachMetres=400;   // kept this near the spot; a start farther off is not loaded for sure
constexpr uint64_t MoveEveryMs=1000,SpotEveryMs=4000;
using Place=std::array<double,3>;
struct Seen { bool match=false,gone=false;std::optional<godmode::Porter> porter;Place at{},start{};unsigned seconds=0; };   // gone: a load, his parameters are another world's
struct Step { std::optional<uint32_t> word;std::optional<Place> move;bool fill=false,out=false,back=false; };   // out, back: it happened now
class Back {
public:
    Step step(const Seen& s,uint64_t now){
        Step r;
        if(s.gone){forget();return r;}
        if(!s.porter)return r;                 // not readable just now: nothing is written, what runs goes on
        const auto& p=*s.porter;
        if(params_&&p.params!=params_)forget();
        if(!s.match){
            if(params_&&(p.flags&ours_))r.word=p.flags&~ours_;
            forget();return r;}
        if(!params_){params_=p.params;ours_=0;}
        // Down at the floor; blood 0 is a death the flag did not stop, and is the game's.
        if(!until_&&p.blood>0&&p.blood<=FloorBlood&&p.full>FloorBlood){
            until_=now+uint64_t(s.seconds)*1000;r.out=true;++outs;
            spot_=std::hypot(s.start[0]-s.at[0],s.start[1]-s.at[1])<=StartReachMetres?s.start:older_.value_or(s.at);movedAt_=0;}
        else if(!until_&&p.blood>FloorBlood&&now>=seenAt_+SpotEveryMs){seenAt_=now;older_=last_?last_:s.at;last_=s.at;}   // where he stood 4 to 8 s ago
        if(until_){
            r.fill=p.blood>0&&p.blood<p.full;
            if(now>=until_){until_=0;r.back=true;}
            else if((!movedAt_||now>=movedAt_+MoveEveryMs)&&(!movedAt_||std::hypot(s.at[0]-spot_[0],s.at[1]-spot_[1])>StayMetres||std::fabs(s.at[2]-spot_[2])>StayMetres)){movedAt_=now;r.move=spot_;}}
        // The flags: added when missing, and only what was added is ever taken off again.
        const uint32_t want=godmode::NeverDead|(until_?godmode::NoDamage|godmode::NoDamageHit:0u);
        const uint32_t add=want&~p.flags,off=ours_&~want&p.flags;
        ours_=(ours_&want)|add;
        if(add||off)r.word=(p.flags|add)&~off;
        return r;}
    unsigned left(uint64_t now) const {return until_>now?unsigned((until_-now+999)/1000):0;}   // seconds; 0: he plays
    bool holds() const {return params_!=0;}
    unsigned outs=0;
private:
    void forget(){params_=until_=movedAt_=seenAt_=0;ours_=0;last_.reset();older_.reset();}
    uint64_t params_=0,until_=0,movedAt_=0,seenAt_=0;uint32_t ours_=0;Place spot_{};std::optional<Place> last_,older_;
};
}
