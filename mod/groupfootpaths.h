#pragma once
#include "image.h"
// Footpaths walked together in group play (opt-in `group_footpaths`; the server's rules `footpaths` and `footpath_days`;
// ../world/README.md, "Footpaths walked together"). The game itself uploads the path its porter walked between two of its
// locations and asks the server for other porters' walks near him (game_offsets.md, "Footpaths: the roads porters
// walk"), but it asks only once after it signs in or loads, and then when the porter comes near another location, at
// most every five minutes: a walk another player makes while this one plays would show much later. So the mod reads the
// server (`…/coop/footpaths` with the notice token, as often as it says) and, when walks of others came after its last
// read, sets the road manager's own "ask again" byte (the one the game's reset sets so that its next idle tick asks for
// the walks near the porter), only while the road manager is idle and the byte clear, at most once a minute. The game
// then asks, takes only walks it does not have yet, fetches and keeps them. Nothing is called; one byte is written, after
// the game's code that reads and writes it was checked to be this build's.
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
namespace mod::groupfootpaths {
// The road system [image+0x7bfa148]; its road manager at +0x628; the manager's state (0..12, 0 idle) at +0x3038 and
// its "ask again" byte at +0x3611.
constexpr uint32_t RoadSystemSlot=0x7bfa148,ManagerAt=0x628,StateAt=0x3038,AskAgainAt=0x3611,States=13;
constexpr uint64_t WaitMinMs=2000,WaitMaxMs=120000,FailWaitMs=10000,CooldownMs=60000;
// The game's code the layout is read from, byte for byte (build 13300582).
// xbox: the same place on the Xbox build (image.h map; -1 any byte), where it is not the same bytes: a different register
// holds the road manager at the state read, and the call's displacement moved.
struct Code {uint32_t rva;std::array<uint8_t,12> bytes;size_t size;const char* what;std::array<int16_t,12> xbox={};};
inline constexpr std::array<Code,5> Checked={{
    {0x2e83424,{0x48,0x8b,0x8e,0x28,0x06,0x00,0x00,0xe8,0xe0,0xf6,0x61,0x00},12,"the road system updates its road manager (+0x628)",
     {0x48,0x8b,0x8e,0x28,0x06,0x00,0x00,0xe8,-1,-1,-1,-1}},
    {0x34a2bbd,{0x49,0x63,0x86,0x38,0x30,0x00,0x00,0x83,0xf8,0x0c},10,"the road manager's state (+0x3038), 0 to 12",
     {0x48,0x63,0x86,0x38,0x30,0x00,0x00,0x83,0xf8,0x0c}},
    {0x349f5d6,{0x80,0xb9,0x11,0x36,0x00,0x00,0x00},7,"the idle tick reads the ask-again byte (+0x3611)",
     {0x80,0xb9,0x11,0x36,0x00,0x00,0x00}},
    {0x349f638,{0xc6,0x83,0x11,0x36,0x00,0x00,0x00},7,"and clears it once it asked",
     {0xc6,0x83,0x11,0x36,0x00,0x00,0x00}},
    {0x34a174a,{0x66,0xc7,0x87,0x10,0x36,0x00,0x00,0x00,0x01},9,"the reset sets it",
     {0x66,0xc7,0x87,0x10,0x36,0x00,0x00,0x00,0x01}},
}};
using Read=std::function<bool(uint64_t address,uint8_t* out,size_t size)>;
using Write=std::function<bool(uint64_t address,uint8_t value)>;
// "" when every checked place is as expected, else what differs.
std::string checkCode(mod::ImageBase base,const Read&);
struct Manager {uint64_t address=0;uint32_t state=0;uint8_t askAgain=0;};
// The road manager, read; nullopt with the reason when there is none (no world loaded) or it is not as expected.
std::optional<Manager> readManager(mod::ImageBase base,const Read&,std::string& why);
// Set the ask-again byte: "" when written, else why not (busy, already set, unreadable, the write refused).
std::string askAgain(mod::ImageBase base,const Read&,const Write&);
// The server's answer (world.h footpathRead).
struct Answer {bool read=false,on=true,full=false;std::string version;uint64_t waitMs=10000;int64_t count=0;std::vector<int64_t> areas;};
Answer parse(const std::string& body);
uint64_t delayAfter(const Answer&,unsigned& failures);
// When to ask the game again: once walks of others came after a read that was not the first (the game asks by itself
// after signing in), when the road manager is idle, and at most once a CooldownMs.
class Refresh {
public:
    void heard(const Answer&);
    bool due(uint64_t nowMs,bool idle) const;
    void done(uint64_t nowMs){pending_=false;last_=nowMs;asked_=true;}
    bool pending() const {return pending_;}
    int64_t heardWalks() const {return walks_;}
private:
    bool pending_=false,asked_=false;uint64_t last_=0;int64_t walks_=0;
};
// One thread of its own reads the server (the game thread never waits on the network).
struct Result {int status=0;std::string body;};
class Poller {
public:
    using Get=std::function<Result(const std::string& since)>;
    Poller(Get,std::function<void(const std::string&)> log);
    ~Poller();
    std::vector<Answer> reads();
private:
    void run();
    Get get_;std::function<void(const std::string&)> log_;std::vector<Answer> reads_;
    std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
