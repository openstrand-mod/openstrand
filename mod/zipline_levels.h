#pragma once
// Zipline levels use the existing world events, independently of the enemies rule. Keep a received level until its
// Net zipline streams in; never raise a save's own zipline, echo a received level, or lower a newer local level.
#include "groupevents.h"
#include "ziplines.h"
namespace mod::ziplines {
constexpr unsigned MaxLevel=3,LevelTries=3,LevelsPerStep=8,MaxLevelNotices=4096;
struct Raise { uint64_t object=0; std::string online; uint32_t level=0; };
class Levels {
public:
    void hear(const std::vector<groupevents::Answer>&);
    std::vector<Raise> step(const std::vector<Zip>&);
private:
    std::map<int64_t,uint32_t> wanted_;
    using Identity=std::pair<std::string,uint64_t>;
    std::map<Identity,std::pair<uint32_t,unsigned>> tries_;
};
}
