// Crates that sides steal from each other (raid.h): one player's game and what it hears, and two games that have to agree. Each MUTANT_RAID_* build must fail.
#include "raid.h"
#include "../common/test_support.h"
using namespace mod::raid;
int main(){
    const Vec3 blue{0,10,0},orange{100,12,0};const std::vector<std::pair<unsigned,Vec3>> homes{{0,blue},{1,orange}};
    {Raid r;CHECK(!r.on()&&r.step({1,0,blue,true,true},5).empty()&&!r.heard(2,1,{0,Did::Took},blue,5));r.begin({});CHECK(!r.on());}
    for(unsigned i=0;i<16;++i)CHECK(word(*read(uint16_t(i)))==i);
    CHECK(!read(16)&&read(word({3,Did::Brought}))->side==3);
    {   // he goes there, has it, says so again and again, and brings it home
        Raid r;r.begin(homes);Self me{7,0,{95,12,0},true,false};CHECK(r.step(me,1000).empty()&&!r.carries(7));
        me.at={98,12,1};auto v=r.step(me,2000);CHECK(v.size()==1&&v[0].side==1&&v[0].did==Did::Took&&!v[0].again&&r.carries(7)==1u&&r.crates()[1].is==Is::Carried);
        me.at={60,12,0};CHECK(r.step(me,3000).empty()&&r.crates()[1].at[0]==60);v=r.step(me,2000+SayAgainMs);CHECK(v.size()==1&&v[0].did==Did::Took&&v[0].again&&r.step(me,2100+SayAgainMs).empty());
        me.at={2,10,0};me.home=true;v=r.step(me,20000);CHECK(v.size()==1&&v[0].did==Did::Brought&&v[0].side==1&&r.crates()[1].is==Is::Home&&r.crates()[1].at==orange&&!r.carries(7));
        me.at=orange;me.at[1]+=9;me.home=false;CHECK(r.step(me,21000).empty());}                                        // a floor above it
    {   // knocked out it lies there: one of the others may take it up, one of its own side sends it home, and after a while it goes by itself
        Raid r;r.begin(homes);Self me{7,0,orange,true,false};r.step(me,1000);me.at={50,11,5};r.step(me,1900);me.able=false;me.at=blue;auto v=r.step(me,2000);CHECK(v.size()==1&&v[0].did==Did::Dropped&&r.crates()[1].is==Is::Lies&&r.crates()[1].at==(Vec3{50,11,5}));   // not in his base, where he stands by then
        me.at={50,11,5};CHECK(r.step(me,3000).empty());me.able=true;v=r.step(me,4000);CHECK(v.size()==1&&v[0].did==Did::Took);me.able=false;r.step(me,5000);
        Self foe{9,1,{51,11,5},true,false};Raid s=r;v=s.step(foe,6000);CHECK(v.size()==1&&v[0].did==Did::SentHome&&s.crates()[1].is==Is::Home);
        me.at={0,10,0};me.able=true;CHECK(r.step(me,5000+LiesMs-1).empty()&&r.crates()[1].is==Is::Lies);r.step(me,5000+LiesMs);CHECK(r.crates()[1].is==Is::Home);
        CHECK(r.step(me,90000).empty());}                                                                                  // beside his own, which stands at home
    {   // with the map open he keeps what he has and takes nothing up; where another one is seen, there is what he carries
        Raid r;r.begin(homes);Self me{7,0,orange,true,false,true};CHECK(r.step(me,1000).empty());me.busy=false;CHECK(r.step(me,1100).size()==1);me.busy=true;CHECK(r.step(me,1200).empty()&&r.carries(7)==1u);
        r.heard(9,1,{0,Did::Took},blue,1300);r.follow(9,{8,10,3},1350);r.follow(5,{1,2,3},1360);CHECK(r.crates()[0].at[0]==8&&r.crates()[1].at==orange);}
    {   // knocked out he is set down in his base, and that may be seen before it is heard: what he had lies where it happened. Whoever leaps so far has it still
        Raid r;r.begin(homes);r.heard(9,1,{0,Did::Took},blue,1000);r.follow(9,{10,10,0},1100);r.follow(9,orange,1200);CHECK(r.crates()[0].at[0]==10);Raid s=r;CHECK(s.heard(9,1,{0,Did::Dropped},orange,1300)&&s.crates()[0].is==Is::Lies&&s.crates()[0].at[0]==10);
        r.follow(9,orange,1200+JumpMs);CHECK(r.crates()[0].at==orange&&r.carries(9)==0u);}
    {   // one at a time
        Raid r;r.begin({{0,blue},{1,orange},{2,{101,12,0}}});Self me{7,0,{100.5,12,0},true,false};CHECK(r.step(me,1000).size()==1);}
    {   // what the others did; nothing that cannot be
        Raid r;r.begin(homes);CHECK(!r.heard(9,1,{1,Did::Took},orange,1000)&&!r.heard(9,1,{2,Did::Took},orange,1000)&&r.heard(9,1,{0,Did::Took},{3,10,0},1000)&&r.carries(9)==0u);
        CHECK(!r.heard(9,1,{0,Did::Took},{12,10,0},6000)&&r.crates()[0].at[0]==12&&!r.heard(5,1,{0,Did::Dropped},{1,1,1},6100)&&!r.heard(7,0,{0,Did::SentHome},blue,6100));
        CHECK(r.heard(9,1,{0,Did::Dropped},{22,10,0},7000)&&r.crates()[0].at[0]==22&&!r.heard(9,1,{0,Did::SentHome},blue,7100)&&r.heard(7,0,{0,Did::SentHome},blue,7200)&&r.crates()[0].is==Is::Home);
        CHECK(r.heard(9,1,{0,Did::Took},blue,8000)&&r.heard(9,1,{0,Did::Brought},orange,9000)&&r.crates()[0].is==Is::Home&&!r.heard(7,0,{0,Did::Brought},blue,9100));
        r.heard(9,1,{0,Did::Took},blue,9500);r.gone(9,{40,10,0},9600);CHECK(r.crates()[0].is==Is::Lies&&r.crates()[0].at[0]==40);}
    {   // whoever carries one and is not heard of any more has lost it: it lies where he was seen last, and goes home from there
        Raid r;r.begin(homes);Self me{7,0,{50,0,0},true,false};r.heard(9,1,{0,Did::Took},blue,1000);r.follow(9,{11,10,0},1100);r.heard(9,1,{0,Did::Took,true},{11,10,0},6000);r.step(me,6000+QuietMs-1);CHECK(r.carries(9)==0u);
        r.step(me,6000+QuietMs);CHECK(r.crates()[0].is==Is::Lies&&r.crates()[0].at[0]==11);r.step(me,6000+QuietMs+LiesMs);CHECK(r.crates()[0].is==Is::Home);}
    {   // two of one side at the same moment: both games give it to the same one, whatever they heard first; much later it is the one who says so
        Raid a,b;a.begin(homes);b.begin(homes);a.step({5,0,orange,true,false},1000);b.step({8,0,orange,true,false},1040);CHECK(a.carries(5)&&b.carries(8));
        a.heard(8,0,{1,Did::Took},orange,1100);b.heard(5,0,{1,Did::Took},orange,1090);CHECK(a.carries(5)&&!a.carries(8)&&b.carries(5)&&!b.carries(8));
        CHECK(a.heard(8,0,{1,Did::Took},orange,1000+SameMs+5000)&&a.carries(8));}
    if(failures)return 1;
    std::puts("PASS: crates that sides steal from each other");return 0;}
