// The cutscene names (cutnames.h) from the story data tables: a root and its name, the name behind the vote's key for each kind, what the
// tables do not know, and the story class.
#include "cutnames.h"
#include "cutscene_game.h"
#include "../data/story/native/story_catalogue.hpp"
#include <cstring>
#include <set>
#include "../common/test_support.h"
using namespace mod::cutnames;
namespace sc=st::storycat;
namespace {
mod::cutstate::Guid guid(const uint8_t* b){mod::cutstate::Guid g;std::memcpy(g.data(),b,16);return g;}
void roots(){
    int story=-1,death=-1;
    for(int i=0;i<sc::kRootCount;++i){
        if(story<0&&sc::RootClassOf(sc::kRoots[i])==sc::kRootStory&&sc::kRoots[i].row>=0)story=i;
        if(death<0&&sc::RootClassOf(sc::kRoots[i])==sc::kRootDeath)death=i;
    }
    REQUIRE(story>=0&&death>=0);
    auto n=ofRoot(guid(sc::kRoots[story].guid));
    CHECK(n.known&&n.story&&n.mission==sc::kRoots[story].mission&&n.cls==sc::kRootStory);
    CHECK(n.name==sc::kDemos[sc::kRoots[story].row].name);   // the cutscene's own name, not the root's
    CHECK(n.text.find(sc::kRoots[story].name)!=std::string::npos);
    auto d=ofRoot(guid(sc::kRoots[death].guid));CHECK(d.known&&!d.story&&d.cls==sc::kRootDeath);
    mod::cutstate::Guid zero{};CHECK(!ofRoot(zero).known);
    mod::cutstate::Guid nobody{};nobody.fill(0xee);CHECK(!ofRoot(nobody).known);
    // A cutscene in the cutscene table that is not a root has its name.
    int only=-1;for(int i=0;i<sc::kCutCount&&only<0;++i)if(sc::FindRoot(sc::kCuts[i].guid)<0)only=i;
    if(only>=0){auto c=ofRoot(guid(sc::kCuts[only].guid));CHECK(c.known&&c.name==sc::kCuts[only].name&&c.cls==-1&&!c.story);}
}
void keys(){
    using mod::cutscene::Kind;
    unsigned checked=0;
    for(int i=0;i<sc::kRootCount;i+=37){
        const auto g=guid(sc::kRoots[i].guid);const auto expected=ofRoot(g);
        for(auto k:{Kind::Movie,Kind::Realtime,Kind::Acting}){
            const auto wire=mod::cutscene::keyOf(mod::cutscene::sequenceId(g,k));
            CHECK(wire>0&&ofKey(wire).known&&ofKey(wire).name==expected.name);++checked;
        }
    }
    CHECK(checked>300);
    int only=-1;for(int i=0;i<sc::kCutCount&&only<0;++i)if(sc::FindRoot(sc::kCuts[i].guid)<0)only=i;
    CHECK(only>=0);   // the data has cutscenes that are not runtime roots
    if(only>=0)CHECK(ofKey(mod::cutscene::keyOf(mod::cutscene::sequenceId(guid(sc::kCuts[only].guid),Kind::Realtime))).name==sc::kCuts[only].name);
    CHECK(!ofKey(0).known&&!ofKey(12345).known);
    // The keys of the roots do not run into one another (a name must not be another cutscene's).
    std::set<int64_t> seen;unsigned clash=0;
    for(int i=0;i<sc::kRootCount;++i)if(!seen.insert(mod::cutscene::keyOf(mod::cutscene::sequenceId(guid(sc::kRoots[i].guid),Kind::Realtime))).second)++clash;
    CHECK(clash==0);
}
}
int main(){
    roots();keys();
    if(failures)std::fprintf(stderr,"cutnames: %u failures\n",failures);else std::puts("cutnames: all checks passed");
    return failures?1:0;
}
