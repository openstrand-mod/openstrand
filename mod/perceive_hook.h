#pragma once
// Which player an enemy attends to, in the game's sensor result, and the two detours that run it (D3 stage 1; perceive.h for
// the rules, perceive_stim.h for the stimuli). The game turns the visual sensor's player channel into one notice, from the
// channel's FIRST record only (DSAINoticeAndKnowledge::ProcessSensorResults 0x2e8daf0, research/enemy-perception.md), so
// with a stimulus for every player's body the bucket may hold several players' records and the first one decides whom the enemy
// notices. Sensor::process runs in a detour of that function, before the original: it attributes each record of the bucket
// to a player through the stimulus's agent, asks the Picker, and swaps the picked player's record to the front (or empties the
// bucket for this call, perceive.h planBucket). It reads and writes only the bucket; the enemy's aim, turn and walk still
// resolve the Sam's actor id to this game's porter (stage 2).
//
// process() runs on the game's AI worker threads: no allocation in the game's memory, no game call, one try_lock (a call that
// cannot have the lock leaves the bucket alone). Everything that writes the game sits behind `group_enemy_perceive_apply`.
#include "perceive.h"
#include "perceive_stim.h"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace mod::perceive {
// One player this game perceives: able (not down, caught, in a private room or cutscene), blocked (a stimulus that has not
// been released yet but may not be perceived: a cutscene, a safe zone, not shown). threat, hitAt: what the authority table knows
// of his blows on the enemies this game runs (authority.h Table::threatOf, the points and when they were last raised; 0: none).
struct View {uint64_t id=0;bool able=true,blocked=false;double threat=0;uint64_t hitAt=0;};
constexpr uint64_t BucketType=1;                 // the player channel
constexpr uint64_t NoticeStoreChannels=0x40,NoticeStoreChannelList=0x48;   // N+0x40: count (i32), N+0x48: the channels' array
constexpr uint64_t ChannelType=0,ChannelCount=8,ChannelRecords=0x10,RecordSize=0x40,RecordStim=0,RecordMetres=0x20;
constexpr int BucketMax=16,ChannelsMax=64;
struct SensorCounters {uint64_t calls=0,skipped=0,swapped=0,cleared=0,leftAlone=0,faults=0,picks=0,changes=0,unknownRecords=0,noChannels=0,noPlayerChannel=0,emptyPlayerChannel=0,typesSeen=0;   // the last four say where a call ended before the pick (typesSeen: a bit per channel type seen)
    // The player channel as the last call read it, bounded to the first four records: whose the record was taken for (a published
    // stimulus's player, this game's own when its agent is not one of ours), its metres, and the raw GameActorID the stimulus
    // carries. The live check of D3 stage 1 reads these: an empty channel or a record of the wrong player is why the enemy did
    // not notice the far body. Filled before the pick rearranges the bucket.
    uint32_t lastCount=0,lastSelf=0;uint64_t lastOwners[4]={},lastStimIds[4]={};float lastMetres[4]={};};
class Sensor {
public:
    Sensor(const stim::Stimuli&,const stim::Calls&);
    // Game thread, every tick: this game's player, whether his Sam can be fought, and the other players' bodies.
    void publish(uint64_t self,bool selfAble,const std::vector<View>&);
    // Game thread: whom the enemies of the world leave alone (a job's `calm`, docs/reference/features/jobs.md): none of them notices a player of
    // `calm`, this game's own or another's. `own`: the notice stores of the enemies of a job, which notice everybody. Nobody: as the game does it.
    void leaveAlone(const std::set<uint64_t>& calm,const std::unordered_set<uint64_t>& own);
    bool leaves() const {return anyCalm_.load(std::memory_order_acquire);}
    enum class Did : uint8_t {Nothing,Skipped,Swapped,Cleared,Fault};
    // Any thread: the notice store `n` of one AI. now: ms.
    Did process(uint64_t n,uint64_t now);
    SensorCounters counters() const {std::lock_guard<std::mutex> l(m_);return c_;}
    uint64_t current(uint64_t n) const {std::lock_guard<std::mutex> l(m_);return picker_.current(n);}
    void clear();
private:
    const stim::Stimuli& stim_;stim::Calls calls_;
    mutable std::mutex m_;
    Picker picker_;uint64_t self_=0;bool selfAble_=true;std::vector<View> views_;SensorCounters c_;uint64_t lastPrune_=0;
    std::set<uint64_t> calm_;std::unordered_set<uint64_t> own_;std::atomic<bool> anyCalm_{false};
    std::unordered_map<uint64_t,int32_t> channelAt_;   // per notice store: where its player channel was last; checked before use
    static constexpr size_t ChannelsKept=1024;
};
namespace hook {
// The two detours: the game's World::RemoveEntityNow (the guard of stim::Stimuli::removing) and, when pick is set, the sensor
// results (Sensor::process). Pins as perceive_stim.h bind. Throws when this build differs or off Windows.
void install(discovery::Sampler&,stim::Stimuli&,Sensor*);
void uninstall();
bool installed();
uint64_t guardCalls();
// What the two detours cost (live checks, "Cost"): the calls and the nanoseconds spent in the mod's part of each (the game's own code is not counted).
struct Cost {uint64_t guardCalls=0,guardNs=0,sensorCalls=0,sensorNs=0,sensorMaxNs=0;};
Cost cost();
}
}
