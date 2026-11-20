#include "travel.h"
#include "serverinfo.h"
#include <cstdio>
#include <limits>
using namespace mod;using namespace mod::travel;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"travel oracle: %s line %d\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct Game {bool free=true,up=false;unsigned answer=dialog::NoAnswer;dialog::Request last;
    dialog::Api api(){return {[this]{return free;},[this](const dialog::Request& r){last=r;up=true;return true;},[this]{return up;},[this]{auto a=answer;answer=dialog::NoAnswer;if(a!=dialog::NoAnswer)up=false;return a;}};}};
int main(){
    State good{true,false,0};CHECK(ready(good,0));
    CHECK(!ready(State{false,false,0},0)&&!ready(State{true,true,0},0)&&!ready(State{true,{},0},0)&&!ready(State{true,false,{}},0)&&!ready(State{true,false,1},0));CHECK(ready(State{true,false,2},2));
    auto a=parse(R"({"format":1,"on":true,"players":[{"id":"18446744073709551615","name":"Bob"}],"news":["Ann is travelling to you."]})");CHECK(a.read&&a.on&&a.players.size()==1&&a.news.size()==1);
    for(auto b:{"{}","bad",R"({"format":1,"on":true,"players":[{"id":"18446744073709551616"}],"news":[]})",R"({"format":1,"on":true,"players":[],"news":[3]})"})CHECK(!parse(b).read);
    auto g=grant(R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":200,"cases":0})");CHECK(g&&g->game==std::array<double,3>({10,20,30}));if(!g)return 1;
    for(auto b:{"{}",R"({"format":1,"target":"2","x":"10","y":20,"z":30,"area":200,"cases":0})",R"({"format":1,"target":"2","x":10,"y":20,"z":30,"area":0,"cases":0})"})CHECK(!grant(b));
    CHECK(body(State{},"2").find("\"cases\":-1")!=std::string::npos);
    auto p=landing(*g,{},true);CHECK(p&&p->position==std::array<double,3>({13,31,20}));CHECK(!landing(*g,{},false));CHECK(!landing(*g,{{13,20,30}},true));CHECK(landing(*g,{{113,20,30}},true));
    for(auto pos:{std::array<double,3>{17000,20,30},{10,17000,30},{10,20,-501},{10,20,3001},{std::numeric_limits<double>::quiet_NaN(),20,30}}){Grant bad=*g;bad.game=pos;CHECK(!landing(bad,{},true));}
    {Decision d;CHECK(!d.take(*g,good,200,100,{},true));d.request("2",100);CHECK(d.take(*g,good,200,100,{},true));CHECK(!d.take(*g,good,200,100,{},true));}
    {Decision d;d.request("3",100);CHECK(!d.take(*g,good,200,100,{},true));d.request("2",100);CHECK(!d.take(*g,good,200,3101,{},true));d.request("2",100);CHECK(!d.take(*g,good,100,101,{},true));d.request("2",100);CHECK(!d.take(*g,good,200,99,{},true));}
    {Game game;Menu menu(game.api());CHECK(menu.start({{"2","Bob"},{"3","Cy"}},0));CHECK(game.last.rows.size()==3);game.answer=0;CHECK(!menu.tick(true,10));CHECK(!menu.tick(true,11));CHECK(game.last.body.find(u"Cy")!=std::u16string::npos);game.answer=1;auto id=menu.tick(true,12);CHECK(id&&*id=="3"&&!menu.active());
     CHECK(menu.start({{"2","Bob"}},20));game.answer=1;CHECK(!menu.tick(false,21));CHECK(menu.start({},30));game.answer=0;CHECK(!menu.tick(true,31));}
    {Game game;serverinfo::Fetch fetch;bool selected=false;fetch.travel=[&]{selected=true;};serverinfo::Screen info(game.api(),fetch,[](const std::string&){});serverinfo::Facts facts;info.tick(true,true,facts,0);CHECK(game.last.rows.back()==u"Go to player");game.answer=1;info.tick(false,true,facts,1);CHECK(selected&&!info.open());}
    if(failures)return 1;
    std::puts("travel mod tests passed");
}
