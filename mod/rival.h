#pragma once
// The best run of a job, to run against (docs/reference/features/jobs.md "The best run"): the server keeps the checked track of the best
// run of each mode (`GET job-best`), and it runs along as a light while a player plays, with the time between them at every checkpoint.
// Pure: the server's answer and the run's clock in, places and differences out.
#include "jobs.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::rival {
struct Best {
    std::string id,digest,mode,name;bool mine=false;uint64_t ms=0;       // whose, and his time
    std::vector<jobs::TrackPoint> track;int64_t lead=0;                   // the track's time when his clock began: he may have waited in the start zone
    std::vector<int64_t> passes;                                          // when he reached each checkpoint, on his clock; -1: not to be seen in the track
};
std::optional<Best> bestOf(const std::string& body,const jobs::Job&,std::string* why=nullptr);
// Where he was at this time of his clock: game axes (x east, y north, z up), curved through the places of the track. Not while he was
// away (a boss's arena) or on a jump further than anyone runs or drives.
std::optional<std::array<double,3>> spot(const Best&,int64_t clock);
struct Lap { unsigned done=0,all=0;std::optional<int64_t> gap; };        // checkpoints reached of all; gap: at the last one, below 0 is ahead of him
class Gap {
public:
    // reached: for each checkpoint of the job, whether this player has it. The difference comes once, when a checkpoint is reached.
    std::optional<int64_t> tick(const Best*,const std::vector<bool>& reached,uint64_t clock);
    unsigned done() const {return done_;}
    void reset(){had_.clear();done_=0;}
private:
    std::vector<bool> had_;unsigned done_=0;
};
std::string said(int64_t gap,const Best&);                               // "1.2 s ahead of Host Sam"
}
