#pragma once
// When to try again after the game refused something that costs it a heavy call (a body made or placed): the waits grow, are
// counted in game-thread ticks that were really played (the caller does not tick while the game is paused or loading), and
// start over at once in a new world (reset) or run out at the next tick (now). Game-free; the rule of the body's creation (OwnBody) and placement (Double).
#include <cstdint>
namespace mod::puppet {
constexpr unsigned RetryTicksPerSecond=20;   // the game-thread tick
// The wait after the n-th failure in a row (0 is the first): 5 s, 30 s, 60 s, 120 s, then 300 s every time.
constexpr unsigned retryWaitTicks(unsigned failure){
    constexpr unsigned seconds[]={5,30,60,120,300};
    constexpr unsigned count=sizeof(seconds)/sizeof(seconds[0]);
#ifndef MUTANT_RETRY_CAP
    return seconds[failure<count?failure:count-1]*RetryTicksPerSecond;
#else
    return seconds[failure%count]*RetryTicksPerSecond;   // the mutant: the waits start over instead of staying long
#endif
}
class Retry {
public:
    void failed(){armed_=true;waited_=0;}                 // the thing failed: the wait for this failure starts
    // One played tick. True once when the wait is over (the caller tries again, and calls failed() if that fails too).
    bool tick(){
        if(!armed_)return false;
#ifndef MUTANT_RETRY_WAIT
        if(++waited_<retryWaitTicks(count_))return false;
#else
        if(++waited_<retryWaitTicks(0))return false;   // the mutant: always the first wait
#endif
        armed_=false;++count_;return true;
    }
    void now(){if(armed_)waited_=retryWaitTicks(count_);}   // a reload: no more waiting, the next tick is the try
    void recovered(){armed_=false;count_=0;waited_=0;}    // it worked: the next failure waits the shortest time again
    void reset(){
#ifndef MUTANT_RETRY_WORLD
        recovered();
#endif
    }
    bool waiting() const {return armed_;}
    unsigned failures() const {return count_+(armed_?1:0);}   // failures in a row so far
    double secondsLeft() const {return armed_?double(retryWaitTicks(count_)-waited_)/RetryTicksPerSecond:0;}
    double nextWaitSeconds() const {return double(retryWaitTicks(count_))/RetryTicksPerSecond;}
private:
    bool armed_=false;unsigned waited_=0,count_=0;
};
}
