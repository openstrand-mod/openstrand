#pragma once
// Lost cargo through the server (../world/README.md "Lost cargo"). The game does the sharing itself while it is signed in
// to the players' own server: what its porter loses is sent as missions, other players' lost cargo is asked for and
// delivered through the game's own calls, and the server answers them (world/lostcargo.h). What the mod adds, with the
// opt-in `lost_cargo_notices`: the owner is told in the game's info log when another player delivered his lost cargo
// ("Bob delivered your lost cargo: 2 cases, 10 likes."), read from the server (GET [/PREFIX]/coop/lost with the notice
// token the launcher took for him) on a thread of its own, every few seconds. What was delivered before the game
// started is not told; each delivery once.
//
// Game-free here: the answer, the sentence, what to tell, and the reader with a stand-in for HTTP.
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::lostcargo {
// One delivery of his lost cargo: the server's id of it, who delivered it (his name there), how many cases, the likes.
struct Delivery { std::string id,by;int64_t cases=0,likes=0; };
struct Answer { bool on=false,full=false;std::string version;std::vector<Delivery> delivered; };
constexpr size_t MaxDeliveries=200,MaxAnswerBytes=256*1024,MaxNameBytes=64;
// The server's answer; nullopt for anything that is not exactly one (bounded).
std::optional<Answer> parse(const std::string& body);
// One line for the info log: "Bob delivered your lost cargo: 2 cases, 10 likes." (`count` deliveries by him at once:
// "Bob delivered 3 of your lost cargo: 5 cases, 30 likes.").
std::u16string sentence(const std::string& by,size_t count,int64_t cases,int64_t likes);
// From the answers to the lines. The first answer is what was there before this game ran: nothing is told. After it,
// each delivery not seen before, once; the deliveries of one porter in one answer are one line.
class Tracker {
public:
    std::vector<std::u16string> take(const Answer&);
    const std::string& since() const {return since_;}   // the version to read from next
private:
    bool first_=true;std::string since_;std::set<std::string> seen_;
};
// When to read again after an answer of `status` (0: none came; 200 read: `good`): PollMs while the server answers,
// backing off to BackoffMs after failures, and never again (0) when the token is refused (401, 403).
constexpr uint64_t PollMs=10000,BackoffMs=60000;
uint64_t delayAfter(int status,bool good,unsigned& failures);
struct Fetched { int status=0;std::string body; };
// The reads on a thread of their own (never the game's): `fetch(target)` is an HTTP GET with the notice token in the mod,
// a function of the test's in a test. Lines and log rows wait until taken.
class Reader {
public:
    using Fetch=std::function<Fetched(const std::string& target)>;
    using Schedule=std::function<uint64_t(int status,bool good,unsigned& failures)>;
    Reader(std::string base,Fetch fetch,Schedule schedule={});   // base: the API path ("/PREFIX" or "")
    ~Reader();
    std::vector<std::u16string> lines();
    std::vector<std::string> logs();
    struct Counters { unsigned reads=0,answers=0,failures=0,told=0;bool refused=false; };
    Counters counters() const;
private:
    void run();
    std::string base_;Fetch fetch_;Schedule schedule_;Tracker tracker_;
    mutable std::mutex lock_;std::condition_variable wake_;bool stop_=false;
    std::deque<std::u16string> lines_;std::deque<std::string> logs_;Counters counters_;
    std::thread thread_;
};
}
