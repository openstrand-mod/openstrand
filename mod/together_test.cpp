// Deliveries made together (together.h) without a game: who counts as near (30 m, the last minute), which completions
// are said (a standard order this porter completed with someone near; never the story, a party's success done by
// request, one already done at load, one with nobody near), what is said (number, cases, premium, the place in the
// server's axes), the record reader, the credits told once and fresh, the lines, and the server's answers.
#include "together.h"
#include "../world/json.h"
#include <cstdio>
#include <cstring>
#define TEST_LABEL "together"
#include "../common/test_support.h"
using namespace mod::together;
using mod::orders::Order;using mod::orders::Unit;
static Order order(uint64_t id,uint16_t state,uint8_t result=1,uint8_t detail=2){Order o;o.id=id;o.state=state;o.result=result;o.detail=detail;return o;}
static std::vector<Unit> rows(uint64_t mission,int n){std::vector<Unit> out;for(int i=0;i<n;++i){Unit u;u.mission=mission;u.unit=uint8_t(i);u.state=1;out.push_back(u);}return out;}
static Near at(uint64_t id,const char* name,double x,double z){return Near{id,name,{x,5,z}};}
static std::string utf8(const std::u16string& s){std::string o;for(char16_t c:s)o+=char(c);return o;}
int main(){
    using mod::orders::Progress;using mod::orders::Available;using mod::orders::Completed;
    const Place here{100,5,200};
    {   // Ann's game: order 7 (no. 414, premium, 3 cases) under way. Bob stands 5 m away; Dee 200 m; Eve rode beside her
        // 50 s ago and is now 80 m away; Fay was beside her 70 s ago only.
        Watch w;std::map<uint64_t,Facts> facts{{7,{PremiumFlag|4,414}}};
        auto four=rows(7,4);four[3].extra=true;   // a row that is no case of the order is not counted
        CHECK(w.step(0,{order(7,Progress,2)},four,facts,here,{at(6,"Fay",101,200)}).deliveries.empty());
        CHECK(w.step(20000,{order(7,Progress,2)},rows(7,3),facts,here,{at(5,"Eve",102,200)}).deliveries.empty());
        CHECK(w.near()==2);
        auto s=w.step(70500,{order(7,SuccessState,Completed)},{},{},here,{at(2,"Bob",105,200),at(4,"Dee",300,200),at(5,"Eve",180,200)});
        CHECK(s.deliveries.size()==1);
        if(s.deliveries.size()==1){auto& d=s.deliveries[0];
            CHECK(d.order==7&&d.number==414&&d.cases==3&&d.premium);
            CHECK(d.helpers==std::vector<uint64_t>({2,5})&&d.names==std::vector<std::string>({"Bob","Eve"}));
            CHECK(d.place==Place({100,200,5}));   // the game's axes: x, y on the ground, z up
            auto b=json::parse(body(d,1));
            CHECK(b.get("order").integer()==7&&b.get("number").integer()==414&&b.get("cases").integer()==3&&b.get("premium").boolean()&&b.get("me").integer()==1);
            CHECK(b.get("helpers").items().size()==2&&b.get("y").real()==200&&b.get("z").real()==5);}
        CHECK(!s.log.empty()&&s.log.back().find("said")!=std::string::npos);
        // Seen completed again: nothing more.
        CHECK(w.step(71500,{order(7,SuccessState,Completed)},{},{},here,{at(2,"Bob",105,200)}).deliveries.empty());}
    {   // Not said: the story (a main order), a party's success the mod asked for, one with nobody near, one already done
        // when the game loaded (the first look learns), and a give-up.
        Watch w;std::vector<Near> bob{at(2,"Bob",101,200)};
        CHECK(w.step(0,{order(1,SuccessState,Completed),order(3,Progress,2,0),order(4,Progress,2),order(5,Progress,2),order(6,Progress,2)},{},{},here,bob).deliveries.empty());
        w.skip(4);
        auto s=w.step(1000,{order(1,SuccessState,Completed),order(3,SuccessState,Completed,0),order(4,SuccessState,Completed),order(5,Progress,2),order(6,Available,1)},{},{},here,bob);
        CHECK(s.deliveries.empty());
        // Order 5 with nobody near (Bob left more than a minute before), then a fresh order with him back: said.
        auto t=w.step(80000,{order(5,SuccessState,Completed),order(8,Progress,2)},{},{},here,{at(2,"Bob",400,200)});
        CHECK(t.deliveries.empty());
        CHECK(w.step(81000,{order(8,SuccessState,Completed)},{},{},here,bob).deliveries.size()==1);
        // A skip is for that completion only: the same order taken again and delivered by hand is said.
        w.skip(9);w.step(82000,{order(9,Progress,2)},{},{},here,bob);
        CHECK(w.step(83000,{order(9,Available,1)},{},{},here,bob).deliveries.empty());   // the request was not taken: given up instead
        w.step(84000,{order(9,Progress,2)},{},{},here,bob);
        CHECK(w.step(85000,{order(9,SuccessState,Completed)},{},{},here,bob).deliveries.size()==1);
        // A load: what was under way is learned again, nothing is said for it at once.
        w.reset();CHECK(w.step(86000,{order(10,SuccessState,Completed)},{},{},here,bob).deliveries.empty());}
    {   // The record reader: the order's flags at +0x30 and the resource's number at +0x40, only for the missions asked.
        const uint64_t base=0x140000000,system=0x200000,array=0x210000,records=0x220000,resource=0x230000;
        std::map<uint64_t,std::vector<uint8_t>> mem;auto put=[&](uint64_t a,const void* p,size_t n){auto& m=mem[a&~0xffffull];m.resize(0x10000);std::memcpy(m.data()+(a&0xffff),p,n);};
        auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};
        q(base+0x7c0aff8,system);q(system+0x108,array);int32_t count=2;put(array,&count,4);q(array+8,records);
        uint64_t id7=7,id8=8;uint32_t flags=PremiumFlag;uint16_t no=414;
        put(records+0x38,&id7,8);put(records+0x30,&flags,4);q(records,resource);put(resource+0x40,&no,2);put(records+0xa0+0x38,&id8,8);
        mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){auto f=mem.find(a&~0xffffull);if(f==mem.end()||(a&0xffff)+n>0x10000)return false;std::memcpy(p,f->second.data()+(a&0xffff),n);return true;},base};
        auto f=readFacts(s,base,{7});CHECK(f.size()==1&&f[7].flags==PremiumFlag&&f[7].number==414);
        CHECK(readFacts(s,base,{}).empty()&&readFacts(s,base,{9}).empty());}
    {   // Credits: each told once; on the first read only the fresh ones (the others are in the like history already).
        Told t;Read r;r.read=true;
        Credit old;old.id="g1";old.from="Ann";old.likes=3;old.age=FreshSeconds+1;Credit fresh=old;fresh.id="g2";fresh.age=10;
        r.credits={old,fresh};auto a=t.take(r);CHECK(a.size()==1&&a[0].id=="g2");
        Credit later=fresh;later.id="g3";r.credits={fresh,later,old};auto b=t.take(r);CHECK(b.size()==1&&b[0].id=="g3");
        CHECK(t.take(Read{}).empty());}
    {   // The lines.
        Credit c;c.from="Ann";c.number=414;c.cases=3;c.likes=3;
        CHECK(utf8(creditLine(c))=="Delivered together with Ann: order no. 414, 3 cases. 3 likes.");
        c.with={"Cee"};c.premium=true;c.cases=1;c.likes=1;c.number=0;
        CHECK(utf8(creditLine(c))=="Delivered together with Ann, Cee: 1 case, premium. 1 like.");
        CHECK(utf8(deliveredLine({"Bob"}))=="Delivered together with Bob: they are credited.");
        CHECK(utf8(deliveredLine({"Bob","Cee","Dee"}))=="Delivered together with Bob, Cee and Dee: they are credited.");
        CHECK(utf8(deliveredLine({"A","B","C","D","E"}))=="Delivered together with A, B, C and 2 more: they are credited.");}
    {   // The server's answers as ../world/together.h writes them.
        auto r=parseRead(R"({"format":1,"on":true,"known":true,"version":"ab-7","full":true,"wait_ms":5000,"credits":[{"id":"gx1","from":"Ann","order":7,"number":414,"cases":3,"premium":false,"likes":3,"age":2,"with":["Cee"]},{"id":"","likes":1}]})");
        CHECK(r.read&&r.version=="ab-7"&&r.waitMs==5000&&r.credits.size()==1&&r.credits[0].from=="Ann"&&r.credits[0].with.size()==1);
        CHECK(!parseRead("nonsense").read&&!parseRead(R"({"format":2,"version":"x"})").read);
        CHECK(parseRead(R"({"format":1,"version":"v","wait_ms":5})").waitMs==WaitMinMs);
        auto s=parseSaid(200,R"({"format":1,"credited":[{"id":2,"name":"Bob","likes":3}],"refused":[{"id":4,"why":"not near"}]})");
        CHECK(s.credited.size()==1&&s.credited[0].first==2&&s.credited[0].second=="Bob"&&s.refused==1);
        auto n=parseSaid(403,R"J({"status":"403","code":403,"message":"off (together-off)"})J");CHECK(n.credited.empty()&&n.message.find("together-off")!=std::string::npos);}
    if(failures){std::fprintf(stderr,"together: %d failures\n",failures);return 1;}
    std::puts("together: near in the last minute only, said once for this porter's own standard deliveries, credits told once and fresh, lines, answers");
}
