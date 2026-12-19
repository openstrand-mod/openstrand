#include "mapicons.h"
#include "image.h"
#include <map>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include "../common/test_support.h"
using namespace mod::mapicons;
static const char* Doc=R"({"format":1,"on":true,"players":[{"id":"7","name":"Ann","x":12.5,"y":-3,"z":4,"yaw":1,"area":200},{"id":"8","name":"Bob","x":1,"y":2,"z":3}]})";
template<class F> bool soon(F f){for(int i=0;i<2000;++i){if(f())return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return f();}
static std::vector<Icon> onBoard(const Board& b){Board::Picture p;b.read(p);return std::vector<Icon>(p.icons.begin(),p.icons.begin()+p.count);}
// The Xbox app's build, its bytes as read from its executable at the places the map gives: accepted; the pinned bytes
// there, or a call that reaches elsewhere: refused.
static void xbox(){
    using namespace mod::mapicons;
    constexpr uint64_t B=0x140000000;
    static const mod::image::Run runs[]={{uint32_t(TextMake),0x196b410,0x10},{uint32_t(TextDrop),0x196b550,0x10},{uint32_t(TextAssign),0x196bb80,0x10},
        {uint32_t(LabelSite),0x374efe1,0x10},{uint32_t(AddItem),0x37560b0,0x20},{uint32_t(LabelStub),0x374cf52,12},{uint32_t(Stub),0x374cb51,12},
        {uint32_t(CallSite),0x374ebe7,0x10},{uint32_t(Gather),0x374f5c0,0x10},{uint32_t(Label),0x3757410,0x10}};
    static const mod::image::Map xmap{"xbox","00",runs,sizeof runs/sizeof runs[0]};
    const mod::image::Base xb(B,&xmap);
    std::map<uint64_t,uint8_t> mem;
    auto put=[&](uint64_t a,std::vector<uint8_t> v){for(size_t i=0;i<v.size();++i)mem[a+i]=v[i];};
    auto image=[&]{mem.clear();
        put(B+0x374ebe7,{0xe8,0xd4,0x09,0x00,0x00,0x48,0x8b,0xcb,0xe8,0xcc,0x60,0x00,0x00});
        put(B+0x374efe1,{0xe8,0x2a,0x84,0x00,0x00,0x48,0x8b,0x4d,0x10});
        put(B+0x37560b0,{0x40,0x55,0x53,0x57,0x41,0x57,0x48,0x8d,0x6c,0x24,0x88,0x48,0x81,0xec,0x78,0x01});
        put(B+0x196b410,{0x48,0x89,0x5c,0x24,0x08,0x48});put(B+0x196bb80,{0x48,0x89,0x5c,0x24,0x08});put(B+0x196b550,{0x48,0x8b,0x09,0xb8,0xff});};
    mod::discovery::Sampler s{[&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},xb};
    s.sections.push_back({B+0x1000,0x4000000,true});
    image();CHECK(checkCode(s).empty());
    image();mem[B+0x374ebe8]^=0x10;CHECK(!checkCode(s).empty());           // the update's call reaches elsewhere
    image();mem[B+0x374efe2]^=0x10;CHECK(!checkCode(s).empty());           // the label call reaches elsewhere
    image();put(B+0x37560b0,{0x40,0x55,0x53,0x57,0x48,0x8d,0xac,0x24,0x60,0xff,0xff,0xff,0x48,0x81,0xec,0xa0});CHECK(!checkCode(s).empty());   // the pinned head
    image();put(B+0x374ebe7,{0xe8,0x08,0x2e,0x00,0x00,0x48,0x8b,0xcb,0xe8,0xe0,0x6f,0x00,0x00});CHECK(!checkCode(s).empty());
    CHECK(xb+Stub==B+0x374cb51&&xb+LabelStub==B+0x374cf52);
}
int main(){
    xbox();
    {   auto a=parse(Doc);CHECK(a.read&&a.on&&a.players.size()==2&&a.players[0].name=="Ann"&&a.players[0].x==12.5&&a.players[0].y==-3&&a.players[0].area==200&&a.players[1].area==0);
        for(auto bad:{"","x","[1]","{\"format\":2}"})CHECK(!parse(bad).read);
        CHECK(!parse(R"({"format":1,"on":false,"players":[]})").on);
        CHECK(parse(R"({"format":1,"on":true,"wait_ms":5000,"players":[]})").waitMs==5000&&parse(Doc).waitMs==0);
        CHECK(pollAfter(2000,0)==2000&&pollAfter(2000,5000)==5000&&pollAfter(2000,999999)==MaxWaitMs&&pollAfter(40000,5000)==40000);}
    {   // His own entry is left out; off or unread: nobody; ids stable, different, never a marker's.
        auto a=parse(Doc);auto v=icons(a,"7");CHECK(v.size()==1&&v[0].x==1&&v[0].z==3);auto w=icons(a,"");CHECK(w.size()==2&&w[0].x==12.5f&&w[0].area==200&&w[0].id!=w[1].id&&w[1].id==v[0].id&&(w[0].id>>48)==0x4d50);
        auto off=a;off.on=false;CHECK(icons(off,"").empty());auto un=a;un.read=false;CHECK(icons(un,"").empty());
        auto bad=a;bad.players[0].x=NAN;bad.players[1].z=2e6;CHECK(icons(bad,"").empty());
        Answer many;many.read=many.on=true;many.players.resize(MaxIcons+9);for(size_t i=0;i<many.players.size();++i)many.players[i].id=std::to_string(i);CHECK(icons(many,"").size()==MaxIcons);}
    {   // Names: each icon its own, without control characters, cut without splitting a pair; unknown ids have none.
        auto v=icons(parse(Doc),"");Board b;b.publish(v);char16_t n[NameChars+1];CHECK(b.nameOf(v[1].id,n)&&std::u16string(n)==u"Bob");CHECK(b.nameOf(v[0].id,n)&&std::u16string(n)==u"Ann");CHECK(!b.nameOf(42,n));
        Icon k;setName(k,"A\nB");CHECK(std::u16string(k.name)==u"AB");setName(k,std::string(NameChars+9,'x'));CHECK(std::u16string(k.name).size()==NameChars);
        setName(k,std::string(NameChars-1,'x')+"\xf0\x9f\x98\x80");CHECK(std::u16string(k.name)==std::u16string(NameChars-1,u'x'));setName(k,"");std::vector<Icon> e{k};e[0].id=5;b.publish(e);CHECK(!b.nameOf(5,n));}
    {   // The item the game gets.
        Icon n;n.x=1.5f;n.y=2.5f;n.z=3.5f;n.id=0x4d50000000000042ull;alignas(16) uint8_t item[ItemSize];std::memset(item,0xee,ItemSize);fillItem(item,n,0xb5);
        float f[4];std::memcpy(f,item,16);CHECK(f[0]==1.5f&&f[1]==2.5f&&f[2]==3.5f&&f[3]==0);CHECK(!std::memcmp(item,item+0x10,16)&&item[0x20]==0xb5&&item[0x21]==0&&item[0x22]==0);
        uint64_t id;std::memcpy(&id,item+0x28,8);CHECK(id==n.id);float alpha;std::memcpy(&alpha,item+0x3c,4);CHECK(alpha==1);for(size_t i=0x50;i<ItemSize;++i)CHECK(!item[i]);}
    {   // Only the area on show; not known on either side: shown. What the game refuses is not counted.
        Board b;std::vector<Icon> v(3);v[0].area=100;v[1].area=200;v[1].x=9;v[2].area=0;v[2].x=5;b.publish(v);std::vector<float> xs;auto add=[&](uint8_t* item){float x;std::memcpy(&x,item,4);xs.push_back(x);return true;};
        CHECK(addIcons(b,200,1,add)==2&&xs==(std::vector<float>{9,5}));xs.clear();CHECK(addIcons(b,0,1,add)==3);CHECK(addIcons(b,200,1,[](uint8_t*){return false;})==0);
        b.publish({});CHECK(addIcons(b,0,1,add)==0&&onBoard(b).empty());std::vector<Icon> lots(MaxIcons+5);b.publish(lots);CHECK(onBoard(b).size()==MaxIcons);}
    {   // The thread: answers reach the board; off and a server gone clear it (after a few failures); the extra icons of a test.
        std::mutex m;Result now{200,Doc};Board b;std::atomic<unsigned> asked{0};
        Link l([&]{std::lock_guard<std::mutex> g(m);++asked;return now;},b,"7",[](bool,unsigned& f){++f;f=std::min(f,5u);return uint64_t(2);});
        CHECK(soon([&]{return onBoard(b).size()==1&&l.counters().on&&l.counters().shown==1;}));
        Icon e;e.x=77;l.setExtra({e});CHECK(soon([&]{return onBoard(b).size()==2&&onBoard(b)[1].x==77;}));l.setExtra({});
        {std::lock_guard<std::mutex> g(m);now.body=R"({"format":1,"on":false,"players":[]})";}CHECK(soon([&]{return onBoard(b).empty()&&!l.counters().on;}));
        {std::lock_guard<std::mutex> g(m);now.body=Doc;}CHECK(soon([&]{return onBoard(b).size()==1;}));
        {std::lock_guard<std::mutex> g(m);now={0,""};}CHECK(soon([&]{return onBoard(b).empty();}));}
    {   unsigned f=0;CHECK(delayAfter(false,f)==PollMs&&delayAfter(false,f)==PollMs&&delayAfter(false,f)==BackoffMs&&delayAfter(true,f)==PollMs&&f==0);}
    if(!failures)std::puts("map icon checks passed");
    return failures?1:0;
}
