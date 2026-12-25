// What lies about to be picked up: who has it, what the others hear, what comes back (picks.h). Every MUTANT_PICKS_* build must fail.
#include "picks.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cmath>
#include <set>
using namespace mod::picks;
namespace {
Thing thing(double x,double z,Id k=Id::Crystal,unsigned back=0,unsigned tint=0,bool own=false,double up=1.1){Thing t;t.at={x,up,z};t.kind=k;t.back=back;t.tint=tint;t.own=own;return t;}
std::vector<unsigned> of(const std::vector<Took>& v){std::vector<unsigned> r;for(auto& t:v)r.push_back(t.index);return r;}
}
int main(){
    {   // on the way from one place to the next, also far and quick; not over his head, not beside him
        CHECK(std::fabs(nearest({0,0,0},{10,0,0},{5,1,1},1.8)-1)<1e-9&&std::fabs(nearest({0,0,0},{10,0,0},{5,3.8,0},1.8)-2)<1e-9&&std::fabs(nearest({0,0,0},{0,0,0},{3,0,4},1.8)-5)<1e-9);
        Picks p;p.begin({thing(5,0),thing(5,2.5),thing(9,0,Id::Crystal,0,0,false,4)},1);
        CHECK(p.on()&&p.crystals()==3&&p.step({0,0,-9},{0,0,0},false,1000).empty());
        CHECK((of(p.step({0,0,0},{20,0,0},false,1100))==std::vector<unsigned>{0})&&p.times(0)==1&&!p.there(0,1100)&&!p.there(0,99999999)&&p.there(1,1100)&&p.taken()==1&&p.found()==1&&!p.every());
        CHECK(p.step({20,0,0},{0,0,0},false,1200).empty());                                      // it does not come back
        CHECK((of(p.step({0,0,0},{20,0,0},true,1300))==std::vector<unsigned>{1,2}));             // a vehicle is wider and higher
        CHECK(p.every()&&p.done(-1,0)&&p.done(-1,3)&&!p.done(-1,4)&&!p.done(3,0));}
    {   // what it gives, and for how long; it comes back; knocked out it is over
        Picks p;p.begin({thing(5,0,Id::Leap,20),thing(5,9,Id::Blood,0)},1);const auto v=p.step({0,0,0},{6,0,0},false,1000);
        CHECK(v.size()==1&&v[0].gives==Id::Leap&&v[0].who==1&&p.left(1,Id::Leap,1000)==15000&&p.left(1,Id::Leap,15999)==1&&!p.left(1,Id::Leap,16000)&&!p.left(2,Id::Leap,1000));
        CHECK(!p.there(0,20999)&&p.again(0,1000)==20000&&p.there(0,21000)&&!p.again(0,21000)&&p.having(Id::Leap,2000)==std::vector<uint64_t>{1});
        CHECK(p.step({5,0,0},{5,0,0},false,21000).size()==1&&p.times(0)==2&&p.left(1,Id::Leap,21000)==15000);p.lose(1);CHECK(!p.left(1,Id::Leap,21001)&&!p.crystals());}
    {   // a surprise is another one each time, and the same in every game
        std::set<int> seen;for(unsigned n=0;n<5;++n){CHECK(surprise(7,42,n)!=surprise(7,42,n+1));seen.insert(int(surprise(7,42,n)));}
        CHECK(seen.size()==5&&!seen.count(int(Id::Crystal))&&!seen.count(int(Id::Surprise)));
        Picks a,b;for(auto* p:{&a,&b})p->begin({thing(5,0,Id::Surprise,5)},p==&a?1:2);
        for(uint64_t t=1000;t<60000;t+=9000){const auto mine=a.step({5,0,0},{5,0,0},false,t);const auto w=a.say(t);CHECK(mine.size()==1&&w);const auto his=b.heard(1,uint16_t(t/1000),*w,t+80);
            CHECK(his.size()==1&&his[0].gives==mine[0].gives&&his[0].who==1&&b.left(1,mine[0].gives,t+80)==a.left(1,mine[0].gives,t));}}
    {   // the others hear of a whole row in few words; one that is lost is made good by the next
        std::vector<Thing> l;for(int i=0;i<30;++i)l.push_back(thing(i*3.,0));
        Picks a,b;a.begin(l,1);b.begin(l,2);uint64_t t=1000;uint16_t seq=0;unsigned words=0;bool lost=false;
        for(int i=0;i<30;++i,t+=100){CHECK(a.step({i*3.-1,0,0},{i*3.+1,0,0},true,t).size()>=1||a.times(unsigned(i)));if(const auto w=a.say(t)){++words;++seq;if(words==2){lost=true;continue;}b.heard(1,seq,*w,t);}}
        CHECK(a.taken()==30&&lost);
        for(int i=0;i<120;++i,t+=100)if(const auto w=a.say(t)){++words;b.heard(1,++seq,*w,t);}
        CHECK(b.taken()==30&&b.every()&&words<=12&&!a.say(t+60000));}
    {   // the very last one is lost: it is said once more
        Picks a,b;a.begin({thing(0,0)},1);b.begin({thing(0,0)},2);a.step({0,0,0},{0,0,0},false,1000);CHECK(a.say(1000)&&b.there(0,1100));std::optional<uint16_t> w;uint64_t t=1000;for(;!w&&t<20000;t+=100)w=a.say(t);CHECK(w&&t<8000&&b.heard(1,2,*w,t).size()==1&&!b.there(0,t)&&!a.say(t+60000));}
    {   // an old word that comes late changes nothing
        Picks a,b;const std::vector<Thing> l{thing(0,0),thing(9,0)};a.begin(l,1);b.begin(l,2);
        a.step({0,0,0},{0,0,0},false,1000);const auto one=a.say(1000);a.step({9,0,0},{9,0,0},false,2000);const auto two=a.say(2000);CHECK(one&&two);
        CHECK(b.heard(1,2,*two,2100).size()==2&&b.heard(1,1,*one,2200).empty()&&b.taken()==2&&b.heard(1,2,*two,2300).empty());}
    {   // two at once: both have it, it counts once
        Picks a,b;const std::vector<Thing> l{thing(0,0),thing(0,30,Id::Shield,30)};a.begin(l,1);b.begin(l,2);
        a.step({0,0,0},{0,0,0},false,1000);b.step({0,0,0},{0,0,0},false,1040);const auto x=a.say(1100),y=b.say(1100);CHECK(x&&y);
        CHECK(a.heard(2,1,*y,1140).size()==1&&b.heard(1,1,*x,1140).size()==1&&a.taken()==1&&b.taken()==1);
        a.step({0,0,30},{0,0,30},false,3000);b.step({0,0,30},{0,0,30},false,3030);a.heard(2,2,*b.say(3100),3140);CHECK(a.left(1,Id::Shield,3200)&&a.left(2,Id::Shield,3200)&&a.times(1)==1&&a.having(Id::Shield,3200).size()==2);}
    {   // in a race everyone has his own: what another took is still there, and he is a giant all the same
        Picks a;a.begin({thing(0,0,Id::Crystal,0,0,true),thing(0,9,Id::Giant,45,0,true),thing(0,18,Id::Giant,45,0,false)},1);
        CHECK(a.heard(2,1,word(0,7),1000).size()==3&&a.there(0,1000)&&a.there(1,1000)&&!a.there(2,1000)&&!a.taken()&&a.left(2,Id::Giant,2000)&&!a.left(1,Id::Giant,2000));}
    {   // by colour
        Picks p;p.begin({thing(0,0,Id::Crystal,0,3),thing(0,9,Id::Crystal,0,3),thing(0,18)},1);p.step({0,0,0},{0,0,9},false,1000);
        CHECK(p.crystals(3)==2&&p.taken(3)==2&&p.every(3)&&p.done(3,0)&&!p.done(-1,0)&&!p.taken(0)&&!p.endless());}
    {   // one that comes back counts as often as it is taken, and is found once
        Picks p;p.begin({thing(0,0,Id::Crystal,5),thing(0,9)},1);for(uint64_t t=1000;t<20000;t+=6000)p.step({0,0,0},{0,0,0},false,t);CHECK(p.taken()==4&&p.found()==1&&p.endless()&&!p.done(-1,0)&&p.done(-1,4)&&!p.done(-1,5));}
    {Picks p;p.begin(std::vector<Thing>(400,thing(0,0)),1);CHECK(p.things().size()==352&&p.heard(2,1,word(31,0x7ff),1000).size()==11&&p.heard(1,2,word(0,1),1000).empty());}
    if(failures)return 1;
    std::puts("PASS: what lies about, who has it, and what the others hear of it");return 0;}
