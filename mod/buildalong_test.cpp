// Several players building one job through the server's own rooms (world/buildrooms.h), with calls that take their time or whose answers are lost.
#include "buildalong.h"
#include "scene.h"
#include "../common/test_support.h"
#include "../world/buildrooms.h"
#include <deque>
#include <memory>
using namespace mod;using buildalong::Along;
namespace {
struct Net { world::BuildRooms rooms;uint64_t serial=1;
    jobclient::Answer call(const std::string& account,const jobclient::Request& q,uint64_t now){
        try{return {200,rooms.step(account,"Porter "+account,json::parse(q.body),int64_t(now),serial++).dump()};}
        catch(const world::BuildRooms::Refused& r){auto v=json::Value::object();v.set("message",r.why);return {r.status,v.dump()};}} };
struct Player { std::string name;jobeditor::Editor e;Along a;std::string tail;std::deque<std::pair<uint64_t,jobclient::Answer>> late;std::vector<Along::Told> told;
    // scene::tail is one per game; here each player's is put in its place while he acts.
    template<class F> auto as(F f){scene::tail()=tail;auto r=f();tail=scene::tail();scene::tail().clear();return r;}
    bool go(const std::string& l){return as([&]{jobeditor::Here h;h.known=true;h.at={0,10,0};return e.apply(l,h).ok;});}
    void step(Net& net,uint64_t now,uint64_t delay=0,bool lost=false){
        while(!late.empty()&&late.front().first<=now){const auto a_=late.front().second;late.pop_front();const auto t=as([&]{return a.answer(a_,e,now);});if(t.news!=Along::News::None)told.push_back(t);}
        if(auto q=as([&]{return a.next(e,{{double(now%1000),2,3},90},now);})){auto r=net.call(name,*q,now);if(lost)r={0,""};late.push_back({now+delay,r});}} };
}
int main(){
    {   Net net;Player ann,bob;ann.name="ann";bob.name="bob";for(auto* p:{&ann,&bob})p->go("new");CHECK(ann.go("put checkpoint 50 10 0")&&ann.go("put mule 100 10 0")&&bob.go("put shelter 5 10 5"));
        uint64_t now=1000;auto run=[&](int n,bool b=true){for(int i=0;i<n;++i){now+=100;ann.step(net,now);if(b)bob.step(net,now);}};
        CHECK(net.rooms.listing(now).items().empty());ann.a.open();run(3,false);CHECK(ann.a.on()&&ann.a.mine()&&ann.told.size()==1&&ann.told[0].news==Along::News::Began);
        auto l=json::Value::object();l.set("builds",net.rooms.listing(now));const auto rooms=jobclient::buildingOf(l.dump());CHECK(rooms.size()==1&&rooms[0].by=="Porter ann"&&rooms[0].name=="New job"&&rooms[0].building==1&&jobclient::buildingOf("x").empty());
        bob.a.join(rooms[0]);run(12);CHECK(bob.told.size()==1&&bob.told[0].news==Along::News::Opened&&bob.e.text()==ann.e.text()&&!bob.a.mine()&&bob.a.by()=="Porter ann"&&bob.tail=="b"&&ann.tail.empty());
        CHECK(ann.a.others().size()==1&&ann.a.others()[0].name=="Porter bob"&&ann.a.others()[0].heading==90&&bob.a.others().size()==1);
        // Both at once, on both sides; what one has chosen the other sees; nothing goes round and round once they are the same.
        CHECK(ann.go("put truck 60 10 5")&&bob.go("put soldier 70 10 5"));run(25);CHECK(ann.e.text()==bob.e.text()&&ann.e.draft().objects.size()==3&&bob.e.draft().objects.back().id.back()=='b');CHECK(ann.a.others()[0].chosen==std::vector<std::string>{bob.e.selected().front()});
        const auto r=ann.e.revision();run(40);CHECK(ann.e.revision()==r);
        // What he drags is not pulled out of his hand, and is not sent before he lets go.
        const auto m=ann.e.draft().objects[0].id;CHECK(bob.go("sel "+m)&&bob.go("drag begin")&&bob.go("moveto 130 10 10"));run(25);CHECK(ann.e.draft().objects[0].spawn.at.x==100&&ann.go("sel none")&&ann.go("set players 4"));run(25);CHECK(bob.e.draft().teamMax==8&&bob.go("moveto 140 10 10")&&bob.go("drag end"));run(30);
        CHECK(bob.e.draft().teamMax==4&&ann.e.draft().objects[0].spawn.at.x==140&&ann.e.text()==bob.e.text());
        // The server was started anew: whoever opened it opens it again, the others keep what they have.
        net.rooms=world::BuildRooms();run(30);CHECK(ann.a.on()&&!bob.a.on()&&bob.told.back().news==Along::News::Over&&bob.e.text()==ann.e.text()&&net.rooms.size()==1);
        const auto q=ann.a.leave();CHECK(q&&!ann.a.on());net.call("ann",*q,now);CHECK(net.rooms.size()==0&&!ann.a.leave());}
    {   // Not here: no such server, no such room, a job nobody may build, a draft that is none.
        Net net;Player p;p.name="p";p.go("new");p.a.open();auto q=p.a.next(p.e,{},1000);CHECK(q&&!p.a.next(p.e,{},5000));CHECK(p.a.answer({404,"{}"},p.e,1100).news==Along::News::Over&&!p.a.on());
        p.a.join({"b77","x","y",1});for(uint64_t t=1000;t<1500;t+=100)p.step(net,t);CHECK(p.told.size()==1&&p.told[0].say.find("no longer built")!=std::string::npos);
        p.a.open();q=p.a.next(p.e,{},9000);CHECK(p.a.answer({403,"{\"message\":\"building is restricted by jobs policy\"}"},p.e,9100).say.find("restricted")!=std::string::npos);
        CHECK(net.call("p",{"","","","{\"job\":\"{}\"}"},1).status==400&&net.call("p",{"","","","{\"id\":\"b1\",\"rev\":1}"},1).status==404&&net.rooms.size()==0);}
    // Four of them at random, slow answers, lost answers, some leaving and coming back: in the end all who are there have the same.
    for(unsigned seed=1;seed<=(std::getenv("SEEDS")?unsigned(std::atoi(std::getenv("SEEDS"))):12u);++seed){uint32_t x=seed*2654435761u;auto rnd=[&](unsigned n){x^=x<<13;x^=x>>17;x^=x<<5;return x%n;};
        Net net;std::vector<std::unique_ptr<Player>> v;for(int i=0;i<4;++i){v.push_back(std::make_unique<Player>());v.back()->name="p"+std::to_string(i);v.back()->go("new");}
        uint64_t now=1000;v[0]->go("put checkpoint 50 10 0");v[0]->a.open();v[0]->step(net,now);v[0]->step(net,now+=100);jobclient::Building room;auto l=json::Value::object();l.set("builds",net.rooms.listing(int64_t(now)));room=jobclient::buildingOf(l.dump()).at(0);
        for(int i=1;i<4;++i)v[size_t(i)]->a.join(room);
        for(int k=0;k<600;++k){now+=100;for(auto& p:v)p->step(net,now,rnd(900),rnd(12)==0);
            auto& p=*v[rnd(4)];if(!p.a.on()&&&p!=v[0].get()){if(rnd(20)==0){p.told.clear();p.late.clear();p.a.join(room);}continue;}
            if(p.told.empty()||k>450)continue;
            static const char* what[]={"mule","soldier","checkpoint","area","shelter","truck","metals","message"};const auto t=p.e.things();const auto& any=t[rnd(unsigned(t.size()))].id;const std::string at=" "+std::to_string(40+rnd(300))+" 10 "+std::to_string(rnd(200));
            switch(rnd(20)){case 0:case 1:case 2:p.go(std::string("put ")+what[rnd(8)]+at);break;case 3:p.go("sel "+any);p.go("moveto"+at);break;case 4:p.go("sel "+any);p.go("set count "+std::to_string(1+rnd(6)));break;case 5:p.go("undo");break;
                case 6:p.go("sel "+any);p.go("link "+t[rnd(unsigned(t.size()))].id);break;case 7:if(rnd(3)==0){p.go("sel "+any);p.go("del");}break;case 8:if(&p!=v[0].get()&&rnd(6)==0){if(auto q=p.as([&]{return p.a.leave();}))net.call(p.name,*q,now);p.late.clear();}break;default:break;}}
        for(int k=0;k<200;++k){now+=100;for(auto& p:v)p->step(net,now);}
        std::string text;for(auto& p:v)if(p->a.on()){if(text.empty())text=p->e.text();if(p->e.text()!=text){CHECK(false);std::fprintf(stderr,"seed %u: %s\n%s\n",seed,text.c_str(),p->e.text().c_str());break;}}
        CHECK(!text.empty()&&v[0]->a.on());for(auto& p:v)for(auto& t:p->told)if(t.news==Along::News::Over&&t.say!="The server does not answer"){CHECK(false);std::fprintf(stderr,"seed %u %s: %s\n",seed,p->name.c_str(),t.say.c_str());}}
    if(!failures)std::puts("buildalong: opened, joined, both at once, a drag left alone, a server started anew, four at random with slow and lost answers");
    return failures?1:0;
}
