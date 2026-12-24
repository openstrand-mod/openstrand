#define TEST_LABEL "startwatch"
#include "startwatch.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace launcher::startwatch;
int main(){
    using Is=Watch::Is;Watch w;
    CHECK(!w.step({10,true,true})&&w.is()==Is::Off&&w.says().empty());
    // As it should: the store takes a while, the game comes, and OpenStrand is in it.
    w.begin(1000,"Steam");CHECK(w.looks()&&!w.step({1010,false,false})&&w.says().empty());
    CHECK(w.step({1030,true,false})&&w.is()==Is::Runs&&w.says().empty());CHECK(w.step({1040,true,true})&&w.is()==Is::Loaded&&!w.looks()&&w.says().empty()&&!w.step({9000,false,false}));
    // It waits for something, then the game comes after all.
    w.begin(1000,"Steam");CHECK(!w.step({1000+SlowS-1,false,false})&&w.step({1000+SlowS,false,false})&&w.is()==Is::Slow&&w.says().rfind("Steam has not",0)==0&&!w.step({1000+SlowS+5,false,false}));
    CHECK(w.step({1000+SlowS+10,true,false})&&w.says().empty());
    // It never comes; a game that comes later than the start is good for is the ordinary one, however soon it is seen.
    w.begin(1000,"Epic Games");CHECK(w.step({1000+NeverS,false,false})&&w.is()==Is::Never&&w.says().find("Epic Games")!=std::string::npos);
    CHECK(w.step({1000+NeverS+60,true,false})&&w.is()==Is::Late&&!w.says().empty());CHECK(w.step({1000+NeverS+90,false,false})&&w.is()==Is::Closed&&w.says().empty());
    // The game runs and nothing of OpenStrand is in it; and when it turns up late all is well.
    w.begin(1000,"Steam");w.step({1020,true,false});CHECK(!w.step({1020+LoadS-1,true,false})&&w.step({1020+LoadS,true,false})&&w.is()==Is::Missing&&!w.says().empty());CHECK(w.step({1020+LoadS+5,true,true})&&w.is()==Is::Loaded&&w.says().empty());
    // A log alone is not the game: another copy wrote it.
    w.begin(1000,"Steam");CHECK(!w.step({1010,false,true})&&w.is()==Is::Waits);w.stop();CHECK(!w.looks());
    for(int i=0;i<=int(Is::Loaded);++i){w.begin(0,"Steam");CHECK(w.word()[0]);}
    if(!failures)std::puts("startwatch tests passed");
    return failures?1:0;
}
