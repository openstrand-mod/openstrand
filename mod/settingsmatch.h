#pragma once
// Difficulty in a shared story (config `setting_match`; docs/reference/features/setting-match.md). Players in one story with different
// difficulty see the same order play differently, so each game says its difficulty (event kind `setting`, key 1, world/orderflags.h)
// and warns in the log and the status screen when the group differs. It never refuses a player and never changes a setting (the
// owner's "no arbitrary guards" rule). The idea and the difficulty read (profile getter 0x2DD4170, byte read 0x2DC8EC0 type 6) come
// from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/settings_match.cpp), checked against this build.
#include "groupevents.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::settingsmatch {
constexpr int64_t Difficulty=1;
constexpr uint64_t ProfileGetRva=0x2dd4170,ByteReadRva=0x2dc8ec0;
groupevents::Event toEvent(int64_t id,int64_t value);
class Book {
public:
    void hear(const groupevents::Event&);
    void mine(int64_t id,int64_t value){mine_[id]=value;}
    // Per setting id: the players whose value differs from this game's, "name=value". Empty when everybody matches.
    std::vector<std::string> differences(int64_t id) const;
    // One line to log when the set of differences changed (else empty); the same text is not returned twice.
    std::string warn(int64_t id);
private:
    std::map<int64_t,std::map<int64_t,std::pair<std::string,int64_t>>> others_;std::map<int64_t,int64_t> mine_;std::map<int64_t,std::string> last_;
};
}
