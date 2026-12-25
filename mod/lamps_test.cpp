// Lamps that shine (lamps.h): what is wanted against what shines, over worlds that come and go. Each MUTANT_LAMPS_* build must fail.
#include "lampkinds.h"
#include "lightkinds.h"
#include "lamps.h"
#include "../common/test_support.h"
#include <cmath>
#include <set>
using namespace mod;using namespace mod::lamps;
int main(){
    uint64_t world=7,next=100;std::map<uint64_t,Lamp> on;unsigned made=0,refuse=0;
    Api a;a.world=[&]{return world;};a.light=[&](const Lamp& l)->uint64_t{++made;if(refuse){--refuse;return 0;}on[++next]=l;return next;};a.out=[&](uint64_t n){CHECK(on.erase(n)==1);};
    Set s(a);std::map<std::string,Lamp> w;for(int i=0;i<20;++i)w["l"+std::to_string(i)]={{double(i),0,5},{1,.8f,.5f},900,12};
    s.step(w);CHECK(s.shining()==PerStep&&on.size()==PerStep);for(int i=0;i<4;++i)s.step(w);CHECK(on.size()==20&&made==20);   // a few at a time, each once
    w["l3"].strength=50;w.erase("l4");s.step(w);CHECK(on.size()==19&&made==21&&s.shining()==19);                            // another one: made anew
    w["bad"]={{NAN,0,0},{1,1,1},10,5};w["far"]={{0,0,0},{1,1,1},10,900};w["dark"]={{0,0,0},{1,2,1},10,5};s.step(w);CHECK(made==21&&!sound(w["bad"])&&!sound(w["far"])&&!sound(w["dark"]));
    refuse=1;w["no"]={{1,1,1},{1,1,1},10,5};for(int i=0;i<5;++i)s.step(w);CHECK(made==22&&on.size()==19);w["no"].reach=6;s.step(w);CHECK(made==23&&on.size()==20);   // refused: not asked for again and again
    on.clear();world=8;s.step(w);for(int i=0;i<4;++i)s.step(w);CHECK(on.size()==20&&made==43);                                // another world: they went with the last one
    world=0;on.clear();s.step(w);CHECK(s.shining()==0&&made==43);world=9;s.step({});CHECK(made==43);
    for(int i=0;i<300;++i)w["m"+std::to_string(i)]={{0,0,double(i)},{1,1,1},10,5};for(int i=0;i<60;++i)s.step(w);CHECK(s.shining()==Most&&on.size()==Most);s.step({});CHECK(on.empty()&&!s.shining());
    {   // moved, not made anew, when only its place is another; when that cannot be done it is made anew
        std::map<uint64_t,Lamp> lit;uint64_t id=0;unsigned moves=0,anew=0;bool can=true;Api b;b.world=[]{return uint64_t(1);};b.light=[&](const Lamp& l){++anew;lit[++id]=l;return id;};b.out=[&](uint64_t n){lit.erase(n);};
        b.move=[&](uint64_t n,const Lamp& l){++moves;if(!can)return false;lit[n]=l;return true;};
        Set t(b);std::map<std::string,Lamp> h{{"hand",{{0,0,5},{1,1,1},100,10}}};t.step(h);
        for(int i=1;i<=30;++i){h["hand"].at[0]=i;t.step(h);}
        CHECK(anew==1&&moves==30&&lit.size()==1&&lit.begin()->second.at[0]==30);
        h["hand"].strength=50;t.step(h);CHECK(anew==1&&moves==31&&lit.begin()->second.strength==50);h["hand"].reach=12;t.step(h);CHECK(anew==2&&lit.size()==1&&lit.begin()->second.reach==12);   // brighter: the same one; further: another
        can=false;h["hand"].at[0]=99;t.step(h);CHECK(anew==3&&lit.size()==1&&lit.begin()->second.at[0]==99);
        h["hand"].at[0]=NAN;t.step(h);CHECK(lit.empty());}
    {   // the nearest, when there are more than there may be
        std::map<std::string,Lamp> all;for(int i=0;i<300;++i)all[std::to_string(i)]={{double(i),0,0},{1,1,1},10,5};
        const auto n=nearest(all,{299,0,0});CHECK(n.size()==Most&&n.count("299")&&!n.count("0")&&n.count(std::to_string(300-int(Most)))&&!n.count(std::to_string(299-int(Most))));CHECK(nearest(n,{0,0,0}).size()==Most);}
    {   // hardly by day, wholly at night
        const auto bright=[](const char* id){return lampkinds::by(lightkinds::bright(lightkinds::find(id)->light));};CHECK(std::fabs(lampkinds::by(1)-.2f)<1e-6f&&lampkinds::by(0)==1&&std::fabs(lightkinds::bright(lightkinds::Light{})-1)<1e-6f);
        CHECK(bright("night")==1&&bright("dark")==1&&bright("evening")>.5f&&bright("evening")<1&&bright("dawn")>.5f&&bright("alarm")>.8f);}
    {   // which pieces shine, and where
        namespace lk=lampkinds;const auto* mast=scenerykinds::find("scenery:mnmd_lght_p011");const auto* one=scenerykinds::find("scenery:mnmd_lght_p005");const auto* two=scenerykinds::find("scenery:mnmd_lght_p004");const auto* ruin=scenerykinds::find("scenery:ruin_buld_p005");
        CHECK(mast&&one&&two&&ruin&&lk::lamp(*mast)&&!lk::lamp(*ruin));
        const auto m=lk::lights(*mast,"");CHECK(m.size()==1&&m[0].at[2]>18&&m[0].at[2]<20&&m[0].rgb==lk::Colours[0].rgb);
        const auto a=lk::lights(*one,"red");CHECK(a.size()==1&&a[0].at[1]>4&&a[0].at[2]>6.5&&a[0].rgb==lk::colour("red")->rgb);
        const auto b=lk::lights(*two,"");CHECK(b.size()==2&&b[0].at[1]<-2.5&&b[1].at[1]>2.5);
        {const auto* tube=scenerykinds::find("scenery:mnmd_lght_p014");CHECK(tube&&lk::lights(*tube,"")[0].rgb==lk::colour("white")->rgb&&lk::lights(*tube,"warm")[0].rgb==lk::Colours[0].rgb&&lk::lights(*tube,"a-colour-to-come")[0].rgb==lk::colour("white")->rgb);}   // its glass glows white
        CHECK(lk::lights(*mast,"off").empty()&&lk::lights(*ruin,"").empty()&&lk::lights(*ruin,"off").empty());                   // a ruin is dark until the job says so
        const auto r=lk::lights(*ruin,"blue");CHECK(r.size()==1&&r[0].reach>=6&&r[0].reach<=60&&r[0].at[2]>0&&r[0].at[2]<=3.1&&lk::lights(*ruin,"a-colour-to-come").size()==1);
        for(auto& k:scenerykinds::Kinds)for(auto& l:lk::lights(k,"warm")){Lamp q{l.at,l.rgb,l.strength,l.reach};if(!sound(q)){CHECK(false);break;}}
        // What stands in a job is a copy of its line in the table: every piece of it is what the line is, a lamp too.
        size_t other=0,lamps=0;for(auto& k:scenerykinds::Kinds){const auto copy=scenerykinds::grown(k,scenerykinds::SizeOwn);const auto x=lk::lights(k,""),y=lk::lights(copy,"");lamps+=!y.empty();
            other+=scenerykinds::lineOf(copy)!=size_t(&k-scenerykinds::Kinds)||&scenerykinds::familyOf(copy)!=&scenerykinds::familyOf(k)||scenerykinds::lookOf(copy)!=scenerykinds::lookOf(k)||x.size()!=y.size()||&lk::own(copy)!=&lk::own(k);}
        CHECK(other==0&&lamps>=20&&lk::lights(scenerykinds::grown(*two,100),"").size()==2&&lk::lights(scenerykinds::grown(*one,100),"red")[0].at==a[0].at);}
    if(failures)return 1;
    std::puts("PASS: lamps, as many as are wanted");return 0;
}
