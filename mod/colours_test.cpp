#include "colours.h"
#include "nametag.h"
#include "notice.h"
#include "chat.h"
#include "serverinfo.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <atomic>
#include <chrono>
using namespace mod;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"colour adapter oracle: %s at %d\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
int main(){
    std::set<uint32_t> seen;
    for(auto c:colours::Palette){CHECK(seen.insert(c.rgb).second);double light=0;const double weights[]={.2126,.7152,.0722};for(unsigned i=0;i<3;++i){double v=double((c.rgb>>(16-i*8))&255)/255;light+=weights[i]*(v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4));}CHECK((light+.05)/.05>=3&&(1.05/(light+.05))>=3);}
    auto roster=colours::parse(R"({"format":1,"palette":1,"players":[{"id":"18446744073709551615","colour":0},{"id":"2","colour":1}]})");
    CHECK(roster&&colours::lookup(*roster,UINT64_MAX)==colours::rgb(0)&&colours::lookup(*roster,2)==colours::rgb(1)&&!colours::lookup(*roster,3));
    for(auto body:{R"({"format":1,"palette":1,"players":[{"id":"1","colour":8}]})",R"({"format":1,"palette":1,"players":[{"id":"1","colour":true}]})",R"({"format":1,"palette":1,"players":[{"id":"0","colour":0}]})",R"({"format":1,"palette":1,"players":[{"id":"1","colour":0},{"id":"1","colour":1}]})",R"({"format":1,"palette":1,"players":[{"id":"18446744073709551616","colour":0}]})","{}"})CHECK(!colours::parse(body));
    CHECK(colours::describe(*roster)=="COLOURS 2 players: 2=orange 18446744073709551615=blue\n"&&colours::describe({})=="COLOURS 0 players:\n");
    // Names and live colour changes use the record's own id, with no generated markup.
    nametag::Api a;uint32_t tinted=0;unsigned made=0;a.create=[&](const auto&,const auto&){++made;return 7;};a.move=[](auto,const auto&){};a.remove=[](auto){};a.tint=[&](uint64_t id,uint32_t rgb){CHECK(id==7);tinted=rgb;};
    nametag::Tag tag(a,[](const auto&){});std::array<double,3> at{1,2,3};tag.tick(true,u"Same name",&at,colours::rgb(1));CHECK(tinted==colours::rgb(1));tag.tick(true,u"Same name",&at,colours::rgb(2));CHECK(tinted==colours::rgb(2)&&made==1);
    notice::Api n;colours::Text shown;n.show=[](const auto&,auto){return true;};n.showColoured=[&](const colours::Text& text,uint8_t){shown=text;return true;};notice::Notifier notices(n,[](const auto&){});notices.partnerless();notices.chat(u"Ann: hi",10000,colours::rgb(2),3);notices.tick(10000,true,false,"");CHECK(shown.text==u"Ann: hi"&&shown.rgb==colours::rgb(2)&&shown.nameUnits==3);
    auto chat=chat::parse(R"({"format":1,"on":true,"next":2,"lines":[{"name":"Ann","text":"hi","colour":2}]})");CHECK(chat.read&&chat.lines[0].colour==2);
    {std::atomic<unsigned> reads{0};chat::Link link([&](const auto&){++reads;return chat::Result{200,R"({"format":1,"on":true,"next":2,"lines":[{"name":"Ann","text":"hi","colour":2}]})"};},[](const auto&){return chat::Result{};});
     for(unsigned i=0;i<100&&!link.counters().received;++i)std::this_thread::sleep_for(std::chrono::milliseconds(2));
     auto lines=link.takeColoured();CHECK(reads&&lines.size()==1);if(lines.size()==1)CHECK(lines[0].rgb==colours::rgb(2)&&lines[0].nameUnits==3&&lines[0].text==u"Ann: hi");}
    serverinfo::Facts f;f.nearby={"Sam","Sam"};f.nearbyColours={colours::rgb(1),colours::rgb(2)};auto page=serverinfo::pages(f,{}).front();auto spans=serverinfo::nameColours(f,page);CHECK(spans.size()==2);if(spans.size()==2){CHECK(spans[0].rgb!=spans[1].rgb&&page.substr(spans[0].start,spans[0].length)==u"Sam"&&page.substr(spans[1].start,spans[1].length)==u"Sam");}
    // Background fetch reaches the same lookup; shutdown wakes its long polling interval.
    std::atomic<unsigned> reads{0};{colours::Link link([&]{++reads;return colours::Result{200,R"({"format":1,"palette":1,"players":[{"id":"7","colour":3}]})"};});for(unsigned i=0;i<100&&!link.get(7);++i)std::this_thread::sleep_for(std::chrono::milliseconds(2));CHECK(reads&&link.get(7)==colours::rgb(3)&&(link.roster()==colours::Roster{{7,3}}));}
    if(!failures)std::puts("palette contrast, ID lookup, strict parsing and colour presentation metadata passed");
    return failures?1:0;
}
