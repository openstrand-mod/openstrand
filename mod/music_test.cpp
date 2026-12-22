#include "music.h"
#include "../common/test_support.h"
#include <map>
#include <set>
using namespace mod::music;
int main(){
    // One song at a time: the next one fades the last, each is given back once silent and only once, one that ends by itself too.
    std::set<uint64_t> plays;std::vector<uint64_t> gone;std::map<uint64_t,unsigned> faded;std::map<uint64_t,double> where;uint64_t next=100;bool refuse=false;
    Api a;a.play=[&](uint64_t sound,const std::array<double,3>&)->uint64_t{if(refuse||!sound)return 0;plays.insert(++next);return next;};a.place=[&](uint64_t i,const std::array<double,3>& at){where[i]=at[0];};
    a.playing=[&](uint64_t i){return plays.count(i)>0;};a.stop=[&](uint64_t i,unsigned ms){faded[i]=ms;};a.destroy=[&](uint64_t i){gone.push_back(i);};
    Deck d(a);Track t,u;t.id=21;t.sound=1;u.id=22;u.sound=2;Track none;none.id=5;
    CHECK(!d.play(none,0)&&d.song()==0&&d.play(t,1000)&&d.song()==21);d.hear({7,0,0});CHECK(where[101]==7);d.step(2000);CHECK(gone.empty());
    CHECK(d.play(u,3000)&&d.song()==22&&faded[101]==Deck::FadeMs);d.hear({8,0,0});CHECK(where[101]==8&&where[102]==8);d.step(3500);CHECK(gone.empty());plays.erase(101);d.step(6000);CHECK(gone==std::vector<uint64_t>{101});d.step(6250);CHECK(gone.size()==1);
    refuse=true;CHECK(!d.play(t,7000)&&d.song()==22);refuse=false;                                    // refused: what played goes on
    plays.erase(102);d.step(8000);CHECK(d.song()==0&&gone.size()==2);                                 // over by itself
    CHECK(d.play(t,9000));d.step(9500);CHECK(d.song()==21);d.stop(10000,500);CHECK(d.song()==0&&faded[103]==500);d.step(11000);CHECK(gone.size()==2);d.step(10000+Deck::GiveUpMs);CHECK(gone.size()==3);   // it would not end: given back all the same
    if(!failures)std::puts("music: one song at a time, faded, given back once");
    return failures?1:0;
}
