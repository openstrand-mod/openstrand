#pragma once
#include "image.h"
// What other players build, at once (opt-in with `build_received` in group play; ../world/README.md, "What others build,
// at once"). The game asks the server for other players' structures only when it loads an area, and only for some kinds,
// so what another player builds while this one plays would appear at his next load of that area, or never (a
// generator). The mod reads `…/coop/built` instead, every few seconds, with the notice token, and asks the game's own
// construction queue for each structure it lacks: the Net variant, at the server's place, with the server's online id,
// made without the range, placement and area checks as received structures are (mod/received.h). Removed ones are taken
// down (Net only). Under a world that is the server's, the copies carry this server's id, so they stand, and the save
// leaves them out; the plan builds them again after a load.
//
// Game-free here: the answer, the kinds, the rotation, and the plan (what to build, what to take down, when to give up).
#include "structures.h"
#include "structure_social.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <set>
#include <string>
#include <vector>
namespace mod::livebuild {
constexpr uint64_t WaitMinMs=1000,WaitMaxMs=60000,FailWaitMs=10000;   // the server's pace, bounded; after a failed read
constexpr double NearMetres=2000;          // only structures within this of the porter are built (the rest wait)
constexpr unsigned BuildsPerStep=4;        // at most this many asked of the game in one step
constexpr unsigned TriesPerPiece=3;        // a structure the game does not keep after this many asks is given up
constexpr uint64_t RetryMs=10000;          // how long an asked structure has to appear before it is asked again
// A climbing rope's line, as the game's builder for received structures (0x2c5f880) puts the server's "ri" into the
// construction request: the length at request +0x578 and the unit direction at +0x57c..+0x587 (game_offsets.md, "A
// climbing rope's line"). Without "ri" that builder uses 30 m along (1, 0, 0); a request left at zero makes a rope of
// no length, and the game crashed when a porter climbed down one (tester report 2026-12-03).
struct Rope { float length=30; std::array<float,3> direction{1,0,0}; };
constexpr bool isRope(uint8_t type){return type>=27&&type<=29;}   // Stage, Player, Net FieldRope
// "ri" {p, h, l}: pitch and heading in degrees and the length, each times 10^exp; as the game reads them (angles over
// 10^exp with exp below 0 counted as 0, the length over 10^exp with exp of 0 or less counted as 2). The game's default
// when "ri" is missing, not whole, or its length is not above zero.
Rope ropeOf(int64_t pitch,int64_t heading,int64_t length,int64_t exp);
// "bi" {a}: a bridge's, chiral bridge's or jump stand's angle, in radians as the game's builder reads it: a bridge's
// `a` over 10^exp degrees (an exp below 1: `a` thousandths of a degree), a chiral bridge's or jump stand's over
// 10^max(exp, 0) degrees. Without "bi" the copy stands at 0.
float angleOf(uint8_t netType,int64_t a,int64_t exp);
// data: the per-kind request data (structures.h KindData) of a rope (its line) or a bridge, chiral bridge or jump stand
// (its angle); nothing for other kinds.
struct Piece { std::string id; uint8_t type=0; structures::Transform at; structure_social::Metadata social; Rope rope; std::optional<structures::KindData> data;
               bool said=false; };   // said: its id is the game's own online service's (world.h builtSay), not a group server's
struct Answer { bool read=false,full=false,more=false; std::string version; uint64_t waitMs=3000;
                std::vector<Piece> pieces; std::vector<std::string> removed; unsigned skipped=0; };
// The Net construction type for a server letter (`st` "30" picks the 30 m bridge); 0 for a kind the mod does not build.
uint8_t netType(char letter,const std::string& st);
// The rows (right, forward, up) for the server's rx, ry, rz in degrees: the inverse of the game's decomposition at
// 0x19c1270 (mod/game_offsets.md, what the upload body holds).
std::array<float,9> rotationOf(double rxDegrees,double ryDegrees,double rzDegrees);
Answer parse(const std::string& body);
// For a game that is on its own online service (config `game_service`): only pieces whose ids that service gave. One a friend's game uploaded to the group's server has an id the
// service has never heard of, and after a load the game would ask it about that. Returns how many were left out.
unsigned onlySaid(Answer&);
uint64_t delayAfter(const Answer&,unsigned& failures);
// A construction record the game holds, as the plan needs it. state: the object's +0x36 (record +0x1e): 0 not built,
// 1 out of range, 2 in range, 3 being taken down, 4 being made.
// id: the construction id (record +0x18); object: the construction object.
struct Seen { std::string online; uint8_t owner=0,state=0; std::array<double,3> position{}; uint32_t id=0; uint64_t object=0; };
// The game takes a structure down (state 3) when it cannot stand where it was asked for: a climbing anchor with nothing
// under its point (DSFieldRopeConstructionPoint's update 0x2d23d70 casts 1 m down; game_offsets.md "A climbing rope's
// line"), as when the builder's anchor stood on something this player's world lacks. Such a record is not standing: the
// plan asks again after the retry wait and gives the piece up after TriesPerPiece asks, instead of building it again
// every few seconds. A structure counts as kept only once it has stood KeptAfterWaits retry waits since it was last
// asked for: one the game drops a moment after it appears (a jump stand whose ground rays miss at a near-flat angle,
// DSJumpStandConstructionPoint's settle 0x2cf5700, live 2026-12-07: built again at each retry) is given up the same way.
constexpr uint8_t Removing=3;
constexpr unsigned KeptAfterWaits=3;
// extra: copies the mod made of a structure the game now holds twice (its own find built the same online id again, live
// 2026-12-07): the mod's record goes, exactly that object (takeDown), the game's stays (it carries the creator, the
// angle, the materials, and the game refreshes it). With no copy of the game's, one of the mod's stays.
struct Step { std::vector<Piece> build; std::vector<Seen> remove,extra; std::vector<std::string> givenUp; unsigned twice=0; };
class Plan {
public:
    void take(const Answer&);   // a read: a full one replaces what is wanted, else it adds and removes
    // What to do now: records the game holds, the porter's place (when known), the time.
    Step step(const std::vector<Seen>& records,const std::array<double,3>& porter,bool porterKnown,uint64_t now);
    size_t wanted() const {return wanted_.size();}
    const Piece* find(const std::string& id) const {auto p=wanted_.find(id);return p==wanted_.end()?nullptr:&p->second;}
    bool idle() const {return wanted_.empty()&&drop_.empty();}
    const std::string& since() const {return version_;}
    // A record the mod asked the game for (the id queueConstruct returned), for that online id.
    void made(const std::string& online,uint32_t id){if(id)made_[id]=online;}
private:
    std::map<uint32_t,std::string> made_;
    std::map<std::string,Piece> wanted_;std::set<std::string> drop_,givenUp_;std::map<std::string,unsigned> tries_;std::map<std::string,uint64_t> askedAt_;
    std::string version_;
};
// Take one of the mod's own copies down, exactly that object (the manager's removal, live 2026-12-07: object +0xaa |= 0x40
// and +0xab |= 1, state 3 the next frame, slot freed; neighbours untouched). Its online id is emptied first (+0xb8 = the
// static empty string, image+0x4562cb0): the teardown (0x2c45760 -> uploader +0x30) marks the online element of that id
// Removed, and that element is the game's copy's. Only while the object is still that record (id +0x30, owner 2 at
// +0xb2) and not marked yet. Game thread.
using Read=std::function<bool(uint64_t,void*,size_t)>;
using Write=std::function<bool(uint64_t,const void*,size_t)>;
constexpr uint64_t EmptyString=0x4562cb0;
bool takeDown(const Read&,const Write&,mod::ImageBase base,const Seen&);
// The reads, on a thread of their own at the server's pace: each answer read is kept for the game thread (take), and
// `since` follows the last one. If the game thread does not take them for a while, they are dropped and the next read
// is a full one.
constexpr size_t AnswersKept=16;
struct Result { int status=0; std::string body; };
class Reader {
public:
    using Get=std::function<Result(const std::string& since)>;
    Reader(Get,std::function<void(const std::string&)> log);
    ~Reader();
    std::vector<Answer> take();
    uint64_t reads() const {return reads_.load(std::memory_order_relaxed);}
private:
    void run();
    Get get_;std::function<void(const std::string&)> log_;std::vector<Answer> answers_;std::string since_;
    std::atomic<uint64_t> reads_{0};std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
}
