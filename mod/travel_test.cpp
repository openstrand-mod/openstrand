#include "travel.h"
#include "serverinfo.h"
#include "structures.h"
#include <cstring>
#include <cstdio>
#include <limits>
#include "../common/test_support.h"
using namespace mod;using namespace mod::travel;
struct Game {bool free=true,up=false;unsigned answer=dialog::NoAnswer;dialog::Request last;
    dialog::Api api(){return {[this]{return free;},[this](const dialog::Request& r){last=r;up=true;return true;},[this]{return up;},[this]{auto a=answer;answer=dialog::NoAnswer;if(a!=dialog::NoAnswer)up=false;return a;}};}};
int main(){
    State good{true,false,0};CHECK(ready(good,0));
    CHECK(!ready(State{false,false,0},0)&&!ready(State{true,true,0},0)&&!ready(State{true,{},0},0)&&!ready(State{true,false,{}},0)&&!ready(State{true,false,1},0));CHECK(ready(State{true,false,2},2));
    auto a=parse(R"({"format":1,"on":true,"players":[{"id":"18446744073709551615","name":"Bob"}],"news":["Ann is travelling to you."]})");CHECK(a.read&&a.on&&a.players.size()==1&&a.news.size()==1);
    for(auto b:{"{}","bad",R"({"format":1,"on":true,"players":[{"id":"18446744073709551616"}],"news":[]})",R"({"format":1,"on":true,"players":[],"news":[3]})"})CHECK(!parse(b).read);
    auto g=grant(R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":200,"cases":0})");CHECK(g&&g->game==std::array<double,3>({10,20,30}));if(!g)return 1;
    for(auto b:{"{}",R"({"format":1,"target":"2","x":"10","y":20,"z":30,"area":200,"cases":0})",R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":0,"cases":0})"})CHECK(!grant(b));
    for(auto b:{R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":1e50,"cases":0})",R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":200,"cases":0.5})",R"({"format":1.5,"target":"2","x":10,"y":20,"z":30,"area":200,"cases":0})"})CHECK(!grant(b));
    CHECK(!parse(R"({"format":1,"on":true,"players":[{"id":"2","name":"Bob"},{"id":"2","name":"Bob"}],"news":[]})").read);
    {std::vector<uint8_t> raw(size_t(mod::structures::MaxRecords)*mod::structures::Stride);uint64_t base=0x10000000,vt=base+0x100,second=vt+16;uint32_t id=100;
     CHECK(mod::travel::structures(raw,base,0x1000)->empty());
     const uint64_t menu=0xdeadbeef;std::memcpy(raw.data()+8,&menu,8);
     std::memcpy(raw.data(),&vt,8);std::memcpy(raw.data()+16,&second,8);std::memcpy(raw.data()+0x18,&id,4);std::memcpy(raw.data()+0x28,g->game.data(),24);
     auto decoded=mod::travel::structures(raw,base,0x1000);CHECK(decoded&&decoded->size()==1&&decoded->front()==g->game);
     const double bad=std::numeric_limits<double>::quiet_NaN();std::memcpy(raw.data()+0x28,&bad,8);CHECK(!mod::travel::structures(raw,base,0x1000));
     // The Xbox app's build lays a class's two pointers out at another distance (structures.h classPair): still a structure.
     static const mod::image::Map xbox{"xbox","00",nullptr,0};const uint64_t far=base+0x500;std::memcpy(raw.data()+16,&far,8);std::memcpy(raw.data()+0x28,g->game.data(),24);
     auto there=mod::travel::structures(raw,mod::ImageBase(base,&xbox),0x1000);CHECK(there&&there->size()==1);CHECK(mod::travel::structures(raw,base,0x1000)->empty());
     raw.pop_back();CHECK(!mod::travel::structures(raw,base,0x1000));}
    CHECK(body(State{},"2").find("\"cases\":-1")!=std::string::npos);
    auto p=landing(*g,{},true);CHECK(p&&p->position==std::array<double,3>({13,31,20}));CHECK(!landing(*g,{},false));CHECK(!landing(*g,{{13,20,30}},true));CHECK(landing(*g,{{113,20,30}},true));
    for(auto pos:{std::array<double,3>{17000,20,30},{10,17000,30},{10,20,-501},{10,20,3001},{std::numeric_limits<double>::quiet_NaN(),20,30}}){Grant bad=*g;bad.game=pos;CHECK(!landing(bad,{},true));}
    {Decision d;CHECK(!d.take(*g,good,200,100,{},true));d.request("2",100);CHECK(d.take(*g,good,200,100,{},true));CHECK(!d.take(*g,good,200,100,{},true));}
    {Decision d;d.request("3",100);CHECK(!d.take(*g,good,200,100,{},true));d.request("2",100);CHECK(!d.take(*g,good,200,3101,{},true));d.request("2",100);CHECK(!d.take(*g,good,100,101,{},true));d.request("2",100);CHECK(!d.take(*g,good,200,99,{},true));}
    // A refusal names its own cause, and a plan clears it.
    {Decision d;auto why=[&](const State& s,uint32_t area,uint64_t now,const std::vector<std::array<double,3>>& near,bool known){d.request("2",100);d.take(*g,s,area,now,near,known);return d.why();};
     auto foot=good;foot.play=false;
     CHECK(why(good,200,3101,{},true).find("too late")!=std::string::npos);CHECK(why(good,100,101,{},true).find("region")!=std::string::npos);
     CHECK(why(foot,200,101,{},true).find("on foot")!=std::string::npos);CHECK(why(good,200,101,{{13,20,30}},true).find("close to a structure")!=std::string::npos);
     CHECK(why(good,200,101,{},false).find("could not be read")!=std::string::npos);CHECK(why(good,200,101,{},true).empty());}
    {Game game;Menu menu(game.api());CHECK(menu.start({{"2","Bob"},{"3","Cy"}},0));CHECK(game.last.rows.size()==3);game.answer=0;CHECK(!menu.tick(true,10));CHECK(!menu.tick(true,11));CHECK(game.last.body.find(u"Cy")!=std::u16string::npos);game.answer=1;auto id=menu.tick(true,12);CHECK(id&&*id=="3"&&!menu.active());
     CHECK(menu.start({{"2","Bob"}},20));game.answer=1;CHECK(!menu.tick(false,21));CHECK(menu.start({},30));game.answer=0;CHECK(!menu.tick(true,31));}
    {Game game;serverinfo::Fetch fetch;bool selected=false;fetch.travel=[&]{selected=true;};serverinfo::Screen info(game.api(),fetch,[](const std::string&){});serverinfo::Facts facts;info.tick(true,true,facts,0);CHECK(game.last.rows.back()==u"Go to player");game.answer=1;info.tick(false,true,facts,1);CHECK(selected&&!info.open());}
    {Game game;serverinfo::Fetch fetch;bool selected=false;fetch.travel=[&]{selected=true;};fetch.start=[]{};
     fetch.poll=[]()->std::optional<std::string>{return R"({"format":1,"settings":[{"text":"Travel is allowed."}]})";};
     serverinfo::Screen info(game.api(),fetch,[](const std::string&){});serverinfo::Facts facts;facts.server=true;
     info.tick(true,true,facts,0);info.tick(false,true,facts,1);CHECK(game.last.rows.size()==3&&game.last.rows.back()==u"Go to player");
     game.answer=2;info.tick(false,true,facts,2);CHECK(selected&&!info.open());}
    {Answer off;off.read=true;Answer on=off;on.on=true;CHECK(pollMs(on,false)==1000&&pollMs(Answer{},false)==1000&&pollMs(off,true)==1000&&pollMs(off,false)==OffPollMs);}
    if(failures)return 1;
    std::puts("travel mod tests passed");
}
