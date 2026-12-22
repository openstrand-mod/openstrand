#pragma once
// Building one job with others at the same time, this game's side of the server's `job-build` (world/buildrooms.h; docs/reference/features/strandbox.md
// "Building together"): his changes go to the server on top of the newest draft, theirs are put together with his (buildmerge.h), and everyone
// sees where the others look from and what they have chosen. One call at a time; the calls are the caller's. Pure.
#include "jobclient.h"
#include "jobeditor.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::buildalong {
struct Builder { std::string name;std::array<double,3> at{};double heading=0;std::vector<std::string> chosen; };   // at: where he looks from, game axes
struct Look { std::array<double,3> at{};double heading=0; };
class Along {
public:
    static constexpr uint64_t EveryMs=900,SoonMs=250,RetryMs=2500;
    bool on() const {return state_==State::On||state_==State::Opening;}
    bool mine() const {return mine_;}                        // he opened it: he publishes it
    const std::string& by() const {return by_;}
    const std::vector<Builder>& others() const {return who_;}
    // The draft open here is offered to the others; or he goes along with one of theirs, whose draft is loaded when it comes (news: Opened).
    void open(){*this=Along();state_=State::Opening;mine_=true;}
    void join(const jobclient::Building& r){*this=Along();state_=State::Opening;id_=r.id;by_=r.by;joining_=true;}
    // Out of it: the last call says so. The draft stays as it is, his own copy.
    std::optional<jobclient::Request> leave();
    std::optional<jobclient::Request> next(const jobeditor::Editor&,const Look&,uint64_t now);
    enum class News : uint8_t { None, Began, Opened, Changed, Over };
    struct Told { News news=News::None;std::string say; };   // Over: say why
    Told answer(const jobclient::Answer&,jobeditor::Editor&,uint64_t now);
private:
    enum class State : uint8_t { Off, Opening, On };
    State state_=State::Off;bool mine_=false,joining_=false,out_=false,held_=false;std::string id_,by_,sent_;int64_t rev_=0;uint64_t at_=0,revision_=0,changedAt_=0;std::vector<Builder> who_;
};
}
