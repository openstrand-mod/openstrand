#pragma once
// Difficulty in a shared story (config `setting_match`; docs/reference/features/setting-match.md). Players in one story with different
// difficulty see the same order play differently, so each game says its difficulty (event kind `setting`, key 1, world/orderflags.h)
// and warns in the log and the status screen when the group differs. It never refuses a player and never changes a setting (the
// owner's "no arbitrary guards" rule). The idea and the difficulty read (profile getter 0x2DD4170, byte read 0x2DC8EC0 type 6) come
// from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/settings_match.cpp), checked against this build.
#include "discovery.h"
#include "groupevents.h"
#include <optional>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::settingsmatch {
constexpr int64_t Difficulty=1;
constexpr uint64_t ProfileGetRva=0x2dd4170,ByteReadRva=0x2dc8ec0;
groupevents::Event toEvent(int64_t id,int64_t value);
// True when this game should say its setting now: first read, value changed, or SettingRenewSeconds elapsed.
bool shouldSay(int value,int lastValue,uint64_t nowMs,uint64_t lastAtMs);
constexpr uint64_t ProfileGlobalRva=0x7be6a48,ForcedGlobalRva=0x7bf83c0;
// Forced difficulty: the flag byte and the value byte; the profile's block +0x260 and the byte table +0xa0 in it; the type's byte 6.
constexpr uint64_t ForcedOn=0x614,ForcedValue=0x615,ProfileBlock=0x260,ProfileBytes=0xa0,TypeByte=6;
// The game's difficulty as its own getter 0x142E1EF10 gives it: the forced one when [0x147BF83C0]+0x614 is set (+0x615), else the profile's
// byte 6 ([[0x147BE6A48]+0x260]+0xA0 -> [type]); 0..4, anything else 2. Read from memory, nothing called. Empty: not readable yet.
std::optional<int> readDifficulty(const discovery::Sampler&);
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
