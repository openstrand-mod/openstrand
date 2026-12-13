// The lab interpreter's verb table (labverbs.h) without a game: every verb is found once, a verb nothing reads is refused,
// the first word decides (not a later word, not a prefix), and the handlers come in the interpreter's order. Mutants in the
// Makefile (LABVERBS_MUTANTS).
#include "labverbs.h"
#include "spawners.h"
#include <map>
#include <algorithm>
#include <set>
#include "../common/test_support.h"
using namespace mod::labverbs;

static std::vector<Lab> routed(const std::string& word,const char* rest=" 1 S1\n"){return route(word+rest);}
static bool has(const std::vector<Lab>& v,Lab l){return std::count(v.begin(),v.end(),l)==1;}

int main(){
    const auto& t=table();
    std::set<std::string> words;std::set<Lab> labs;
    for(const auto& e:t){words.insert(e.word);labs.insert(e.lab);CHECK(e.lab<Lab::Count);}
    CHECK(t.size()>=120);
    // Every handler has a word (an unreachable case would be dead code) and no word is listed twice for one handler.
    CHECK(labs.size()==size_t(Lab::Count));
    std::set<std::pair<std::string,Lab>> pairs;
    for(const auto& e:t)CHECK(pairs.insert({e.word,e.lab}).second);
    // Each word reaches each of its handlers exactly once, whatever follows it, and nothing else.
    for(const auto& w:words){
        std::set<Lab> own;for(const auto& e:t)if(w==e.word)own.insert(e.lab);
        const auto r=routed(w);
        CHECK(r.size()==own.size());
        for(Lab l:own)CHECK(has(r,l));
        CHECK(std::is_sorted(r.begin(),r.end()));   // handler order is the old chain's order
        CHECK(route(w)==std::vector<Lab>(r.begin(),r.end()));   // the same bare, and with leading blanks
        CHECK(route("  \t"+w+" 1 S1")==r);
    }
    // A verb nothing reads, a blank line, a verb with a suffix or prefix of a known one and the wrong case are refused.
    CHECK(routed("nosuchverb").empty());
    CHECK(route("").empty());CHECK(route("   \n").empty());
    CHECK(routed("perfratex").empty());CHECK(routed("perfrat").empty());CHECK(routed("PERFRATE").empty());CHECK(routed("cart_").empty());
    CHECK(routed("1").empty());
    // The first word decides: a known verb as a later word routes nowhere.
    CHECK(route("nosuchverb perfrate 1 S1").empty());
    CHECK(has(route("perfrate nosuchverb S1"),Lab::PerfRate));
    // Verbs the live kit sends, by handler (each cargo verb and the shared words).
    CHECK(has(routed("create"),Lab::Create));CHECK(has(routed("give"),Lab::Give));CHECK(has(routed("delete"),Lab::Delete));
    CHECK(has(routed("titleload"),Lab::StorySmall)&&has(routed("titleflow"),Lab::StorySmall)&&has(routed("roomwake"),Lab::StorySmall)&&has(routed("ordergate"),Lab::StorySmall)&&has(routed("orderhide"),Lab::StorySmall)&&routed("titleload").size()==1&&routed("titleflow").size()==1&&routed("ordergate").size()==1);
    CHECK(has(routed("list"),Lab::List));CHECK(has(routed("cart"),Lab::Cart));CHECK(has(routed("cartmove"),Lab::CartMove));
    CHECK(has(routed("mule"),Lab::Mule));CHECK(has(routed("mulemove"),Lab::MuleMove));CHECK(has(routed("snapshot"),Lab::Snapshot));
    CHECK(has(routed("catcherend"),Lab::CatcherEnd));CHECK(has(routed("catcher"),Lab::Catcher));
    CHECK(has(routed("mstate"),Lab::MState));CHECK(has(routed("watch"),Lab::WriteWatch));CHECK(has(routed("watchreport"),Lab::WriteWatch));
    CHECK(has(routed("bossstrike"),Lab::StoryBossHit)&&has(routed("bossapplier"),Lab::StoryBossHit));
    CHECK(routed("vehicletackle")==std::vector<Lab>{Lab::VehicleTackle});
    CHECK(routed("timerstart")==std::vector<Lab>{Lab::TimerStart});
    CHECK(routed("cutwatch")==std::vector<Lab>{Lab::StorySmall});
    CHECK(routed("timerstartx").empty());
    CHECK(routed("assetspawn")==std::vector<Lab>{Lab::Asset});
    CHECK(routed("assetdrop")==std::vector<Lab>{Lab::Asset});
    // Shared words: "muleat" is the cargo verb and the registry's, in that order; "move" the record probe's alone.
    {const auto r=routed("muleat");CHECK(r.size()==2&&r[0]==Lab::MuleAt&&r[1]==Lab::MuleCargo);}
    CHECK(routed("move")==std::vector<Lab>{Lab::RecProbe});
    // The spawner verbs come from the spawner module's own names.
    namespace sp=mod::spawners;
    for(const char* v:{sp::CatcherAt,sp::CatcherAtMove,sp::CatcherAtEnd,sp::MuleReinforce,sp::MuleRelease,sp::CatcherKeep,sp::GhostKeep,sp::CatcherKept,
                       sp::CatcherKeepNear,sp::ArenaKeep,sp::ArenaDrop,sp::ArenaRestore,sp::CatcherFar,sp::CatcherFarDrop,sp::SceneFact,sp::MissionCheck,
                       sp::HumanInv,sp::WarriorAt,sp::WarriorRelease,sp::WarriorKeep,sp::WarriorKept,sp::WarriorDrop,sp::WarriorRestore,sp::WarriorBody,
                       sp::HiggsInv,sp::HiggsKeep,sp::HiggsKept,sp::HiggsRestore,sp::HiggsDrop,sp::HiggsAt,sp::HiggsRelease,sp::MissionStart})
        CHECK(routed(v)==std::vector<Lab>{Lab::Spawner});
    if(failures){std::fprintf(stderr,"%u labverbs failures\n",failures);return 1;}
    std::puts("labverbs tests passed");return 0;
}
