// What happens to the world's enemies in group play (groupevents.h), without a game: the server's answer, the body,
// and the courier's order (messages first, then reads since the last version).
#include "groupevents.h"
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <thread>
#include "../common/test_support.h"
using namespace mod::groupevents;
int main(){
    {   // cutplan, step and fact (B4/B5 kinds) round-trip through parse
     auto a=parse(R"({"format":1,"version":"v","events":[{"kind":"cutplan","key":7,"value":2,"party":3,"data":[4,1,2,3]},{"kind":"cutplan","key":7,"value":2,"party":3,"data":[4]},{"kind":"step","key":9,"value":1,"party":2},{"kind":"fact","key":5,"value":1,"name":"a","own":true,"leader":true,"age":2,"stamp":6},{"kind":"fact","key":0,"value":1}]})");
     CHECK(a.read&&a.events.size()==3&&a.events[0].kind=="cutplan"&&a.events[0].data.size()==4&&a.events[1].kind=="step"&&a.events[2].kind=="fact"&&a.events[2].leader&&a.events[2].own&&a.events[2].name=="a");
     Event p;p.kind="cutplan";p.key=7;p.value=2;p.party=3;p.data={4,1,2,3};CHECK(body(p).find("\"data\":[4,1,2,3]")!=std::string::npos);
     // a fifth number (the transition integer, cutfollow.h) is passed on; a sixth is not
     auto t=parse(R"({"format":1,"version":"v","events":[{"kind":"cutplan","key":7,"value":2,"party":3,"data":[4,1,2,3,5]},{"kind":"cutplan","key":8,"value":2,"party":3,"data":[4,1,2,3,5,6]}]})");
     CHECK(t.read&&t.events.size()==1&&t.events[0].data.size()==5&&t.events[0].data[4]==5);
     Event s;s.kind="step";s.key=9;s.value=1;CHECK(body(s).find("\"kind\":\"step\"")!=std::string::npos&&body(s).find("data")==std::string::npos);
    }
    {   // orderdone (onehandin.h): the facility and its state go out with it and come back; what is no facility is dropped
     Event d;d.kind="orderdone";d.key=144;d.value=1;d.data={202,2,4};CHECK(body(d).find("\"data\":[202,2,4]")!=std::string::npos);
     Event n;n.kind="orderdone";n.key=144;n.value=0;CHECK(body(n).find("data")==std::string::npos);
     auto a=parse(R"({"format":1,"version":"v","events":[{"kind":"orderdone","key":144,"value":1,"name":"Anna","data":[202,2,4]},{"kind":"orderdone","key":144,"value":0,"own":true,"data":[]},
        {"kind":"orderdone","key":144,"value":1,"data":[202,9,0]},{"kind":"orderdone","key":0,"value":1},{"kind":"orderdone","key":144,"value":1,"data":[202,2]}]})");
     CHECK(a.read&&a.events.size()==2&&a.events[0].name=="Anna"&&a.events[0].data==(std::vector<double>{202,2,4})&&!a.events[0].own&&a.events[1].own&&a.events[1].value==0);
    }
    {   // orderclaim, orderhide, setting and subtitle (world/orderflags.h): parse keeps the good, drops the bad; body says what the server takes
     auto a=parse(R"({"format":1,"version":"v","events":[
        {"kind":"orderclaim","key":130,"value":1,"party":3,"name":"ann","age":2,"stamp":9,"own":true,"since":7},
        {"kind":"orderclaim","key":130,"value":1,"party":3,"stamp":9},{"kind":"orderclaim","key":0,"value":1,"party":3,"since":7},{"kind":"orderclaim","key":130,"value":2,"party":3,"since":7},
        {"kind":"orderhide","key":130,"value":1,"party":4,"name":"bob"},{"kind":"orderhide","key":1048576,"value":1,"party":4},
        {"kind":"setting","key":1,"value":3,"party":5},{"kind":"setting","key":16,"value":3,"party":5},{"kind":"setting","key":1,"value":1001,"party":5},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"Hello\nthere","speaker":"Deadman","data":[1,1065353216,0,2]},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"","speaker":"x","data":[1,0,0,0]},{"kind":"subtitle","key":77,"value":1,"party":6,"text":"x","speaker":"y","data":[1,0,0]},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"x","speaker":"y","data":[4,0,0,0]x},{"kind":"subtitle","key":78,"value":0,"party":6}]})");
     CHECK(!a.read);   // the stray x above is not JSON: nothing is taken
     a=parse(R"({"format":1,"version":"v","events":[
        {"kind":"orderclaim","key":130,"value":1,"party":3,"name":"ann","age":2,"stamp":9,"own":true,"since":7},
        {"kind":"orderclaim","key":130,"value":1,"party":3,"stamp":9},{"kind":"orderclaim","key":0,"value":1,"party":3,"since":7},{"kind":"orderclaim","key":130,"value":2,"party":3,"since":7},
        {"kind":"orderhide","key":130,"value":1,"party":4,"name":"bob"},{"kind":"orderhide","key":1048576,"value":1,"party":4},
        {"kind":"setting","key":1,"value":3,"party":5},{"kind":"setting","key":16,"value":3,"party":5},{"kind":"setting","key":1,"value":1001,"party":5},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"Hello\nthere","speaker":"Deadman","data":[1,1065353216,0,2]},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"","speaker":"x","data":[1,0,0,0]},{"kind":"subtitle","key":77,"value":1,"party":6,"text":"x","speaker":"y","data":[1,0,0]},
        {"kind":"subtitle","key":77,"value":1,"party":6,"text":"x","speaker":"y","data":[4,0,0,0]},{"kind":"subtitle","key":78,"value":0,"party":6}]})");
     CHECK(a.read&&a.events.size()==5);
     if(a.events.size()==5){
         CHECK(a.events[0].kind=="orderclaim"&&a.events[0].since==7&&a.events[0].own&&a.events[0].name=="ann"&&a.events[0].party==3&&a.events[0].age==2);
         CHECK(a.events[1].kind=="orderhide"&&a.events[1].key==130&&a.events[1].value==1&&a.events[1].name=="bob");
         CHECK(a.events[2].kind=="setting"&&a.events[2].key==1&&a.events[2].value==3&&a.events[2].party==5);
         CHECK(a.events[3].kind=="subtitle"&&a.events[3].text=="Hello\nthere"&&a.events[3].speaker=="Deadman"&&a.events[3].data==(std::vector<double>{1,1065353216,0,2}));
         CHECK(a.events[4].kind=="subtitle"&&a.events[4].value==0&&a.events[4].text.empty());}
     Event c;c.kind="orderclaim";c.key=130;c.value=1;CHECK(body(c)==R"({"kind":"orderclaim","key":130,"value":1})");
     Event t;t.kind="subtitle";t.key=77;t.value=1;t.text="Hi";t.speaker="Sam";t.data={2,5,6,1};CHECK(body(t)==R"({"kind":"subtitle","key":77,"value":1,"text":"Hi","speaker":"Sam","data":[2,5,6,1]})");
     t.value=0;CHECK(body(t)==R"({"kind":"subtitle","key":77,"value":0})");
    }
    {   // titleflow (B9, world/orderflags.h): parse keeps valid entries with leader/own/data, drops malformed; body sends data without party
     auto a=parse(R"({"format":1,"version":"v","events":[
        {"kind":"titleflow","key":1,"value":3,"party":9,"name":"ann","age":1,"stamp":11,"own":false,"leader":true,"data":[2,3,255,1000]},
        {"kind":"titleflow","key":1,"value":5,"party":9,"name":"ann","age":0,"stamp":12,"own":true,"leader":true,"data":[3,255,15,255]},
        {"kind":"titleflow","key":0,"value":1,"party":9,"data":[0,255,255,1000]},
        {"kind":"titleflow","key":1,"value":6,"party":9,"data":[1,255,255,1000]},
        {"kind":"titleflow","key":1,"value":3,"party":9,"data":[0,2,255,1000]},
        {"kind":"titleflow","key":1,"value":3,"party":9,"data":[1,5,255,1000]},
        {"kind":"titleflow","key":1,"value":5,"party":9,"data":[1,255,15,1000]},
        {"kind":"titleflow","key":1,"value":1,"data":[0,255,255,1000]}]})");
     CHECK(a.read&&a.events.size()==2);
     if(a.events.size()==2){
         CHECK(a.events[0].kind=="titleflow"&&a.events[0].key==1&&a.events[0].value==3&&a.events[0].party==9&&a.events[0].leader&&!a.events[0].own&&a.events[0].data==(std::vector<double>{2,3,255,1000}));
         CHECK(a.events[1].kind=="titleflow"&&a.events[1].value==5&&a.events[1].own&&a.events[1].leader&&a.events[1].data==(std::vector<double>{3,255,15,255}));}
     Event e;e.kind="titleflow";e.key=1;e.value=3;e.party=9;e.data={2,3,255,1000};
     CHECK(body(e)==R"({"kind":"titleflow","key":1,"value":3,"data":[2,3,255,1000]})");
    }
    {Refusals r;Event a{"unit",10,1};CHECK(r.log(a,409)&&r.log(a,409)&&r.log(a,500)&&!r.log(a,200));}   // every refusal is logged
    {Refusals r;Event e{"caseready",10,2};CHECK(r.log(e,400)&&!r.log(e,400));CHECK(!r.log(e,200)&&r.log(e,409)&&!r.log(e,409));}
    {auto a=parse(R"({"format":1,"version":"epoch-1","events":[{"kind":"caseready","key":10,"value":2,"party":123,"stamp":44,"age":12,"own":true}]})");
     CHECK(a.read&&a.events.size()==1&&a.events[0].stamp==44&&a.events[0].own&&a.events[0].age==12);
     Event e{"caseready",10,2};e.serial=5;CHECK(body(e)==R"({"kind":"caseready","key":10,"value":2,"serial":5})");}
    // Finishing early (earlyfinish.h): the units asked for, an answer naming the asker; anything else left out.
    {Refusals r;Event e{"finishask",10,7};CHECK(r.log(e,400)&&!r.log(e,400)&&!r.log(e,409));CHECK(!r.log(e,200)&&r.log(e,409));}
    {auto a=parse(R"({"format":1,"version":"e-1","events":[{"kind":"finishask","key":10,"value":1800000000123,"party":5,"stamp":4,"age":3,"name":"Ann","data":[0,63]},
        {"kind":"finishvote","key":10,"value":9,"party":6,"stamp":5,"own":true,"data":[4503599627370496]},{"kind":"finishask","key":10,"value":0,"party":7,"stamp":6},
        {"kind":"finishask","key":10,"value":9,"party":5,"data":[64]},{"kind":"finishask","key":10,"value":9,"party":5,"data":[1,1]},{"kind":"finishask","key":10,"value":9,"party":5},
        {"kind":"finishask","key":10,"value":9,"data":[1]},{"kind":"finishvote","key":10,"value":9,"party":6,"data":[1,2]},{"kind":"finishvote","key":0,"value":9,"party":6,"data":[1]}]})");
     CHECK(a.read&&a.events.size()==3);
     if(a.events.size()==3){CHECK(a.events[0].name=="Ann"&&a.events[0].value==1800000000123LL&&a.events[0].data==(std::vector<double>{0,63})&&a.events[0].age==3);
         CHECK(a.events[1].own&&a.events[1].data[0]==4503599627370496.0&&a.events[2].value==0);}
     Event e{"finishvote",10,9,0,{},{4503599627370496.0}};e.serial=3;CHECK(body(e)==R"({"kind":"finishvote","key":10,"value":9,"serial":3,"data":[4503599627370496]})");}
    for(int status:{400,403}){unsigned posted=0;std::mutex lock;
     Courier c([](const std::string&){return Result{200,R"({"format":1,"version":"old-1","events":[]})"};},
         [&](const std::string&){std::lock_guard<std::mutex> g(lock);++posted;return Result{status,{}};},[](const std::string&){});
     c.send({Event{"finishask",10,2},Event{"finishvote",10,2},Event{"caseready",10,1}});
     std::this_thread::sleep_for(std::chrono::milliseconds(150));auto reads=c.reads();
     CHECK(std::any_of(reads.begin(),reads.end(),[](auto& a){return a.finishRefused;})==(status==400));
     std::lock_guard<std::mutex> g(lock);CHECK(posted==(status==400?2u:3u));}   // the order announcements are not held back with it
    auto a=parse(R"({"format":1,"on":true,"version":"e-4","full":false,"wait_ms":2000,"events":[
        {"kind":"mule","key":4503599627370495,"value":0},{"kind":"camp","key":7,"value":100},{"kind":"tank","key":1,"value":0},{"kind":"gazer","key":"x","value":1}]})");
    CHECK(a.read&&a.on&&!a.full&&a.version=="e-4"&&a.waitMs==2000&&a.events.size()==2);
    if(a.events.size()==2)CHECK(a.events[0]==(Event{"mule",4503599627370495LL,0})&&a.events[1]==(Event{"camp",7,100}));
    CHECK(!parse("{").read&&!parse(R"({"format":2,"version":"x"})").read&&!parse(R"({"format":1,"version":"x","on":false})").on);
    CHECK(body(Event{"mule",5,2})==R"({"kind":"mule","key":5,"value":2})");
    CHECK(levelKey("cxnh5KeW9CCpV")==levelKey("cxnh5KeW9CCpV")&&levelKey("cxnh5KeW9CCpV")!=levelKey("cxnh5KeW9CCpW")&&levelKey("x")>=0&&levelKey("x")<(int64_t(1)<<52));
    CHECK(parse(R"({"format":1,"version":"v","events":[{"kind":"level","key":9,"value":3}]})").events.size()==1);
    // Orders taken together (grouporders.h): a party, where it was taken, what a hand-in left, how long ago.
    {auto o=parse(R"({"format":1,"version":"v","orders":false,"events":[
        {"kind":"order","key":222000,"value":1,"party":77,"age":12,"place":[1.5,2,3]},{"kind":"unit","key":5,"value":1,"party":77,"data":[4294967295,0.5,1]},
        {"kind":"order","key":1,"value":1},{"kind":"order","key":1,"value":1,"party":3,"place":[1,2]},{"kind":"unit","key":1,"value":1,"party":3,"data":[1,2,3,4]}]})");
     CHECK(o.read&&!o.orders&&o.events.size()==2);
     if(o.events.size()==2){CHECK(o.events[0]==(Event{"order",222000,1,77,{1.5,2,3},{}})&&o.events[0].age==12);
         CHECK(o.events[1]==(Event{"unit",5,1,77,{},{4294967295.0,0.5,1}}));}
     CHECK(parse(R"({"format":1,"version":"v","events":[]})").orders);
     CHECK(body(Event{"unit",5,1,77,{},{4294967295.0,0.5,1}})==R"({"kind":"unit","key":5,"value":1,"party":77,"data":[4294967295,0.5,1]})");
     CHECK(body(Event{"order",9,1,77,{1.5,-2,3},{}})==R"({"kind":"order","key":9,"value":1,"party":77,"place":[1.5,-2,3]})");}
    // The order text on a readiness announcement (ordernames.h): the number, category and name are said and read back.
    {Event e{"caseready",1000,1};e.number=414;e.category="main";e.name="Smart Drug Delivery";
     CHECK(body(e)==R"({"kind":"caseready","key":1000,"value":1,"number":414,"category":"main","name":"Smart Drug Delivery"})");
     auto t=parse(R"({"format":1,"version":"v","events":[{"kind":"caseready","key":1000,"value":1,"party":77,"number":414,"category":"main","name":"Smart Drug Delivery"}]})");
     CHECK(t.events.size()==1&&t.events[0].number==414&&t.events[0].category=="main"&&t.events[0].name=="Smart Drug Delivery");
     auto bad=parse(R"({"format":1,"version":"v","events":[{"kind":"caseready","key":1,"value":1,"party":7,"number":-1},{"kind":"caseready","key":2,"value":1,"party":7,"category":"wrong"},{"kind":"caseready","key":3,"value":1,"party":7,"name":"a\nb"}]})");
     CHECK(bad.events.empty());}
    {auto s=parse(R"({"format":1,"version":"v","events":[{"kind":"supply","key":9,"value":0,"party":4,"data":[1,2,3,4,5,6,7,8,9,10,11,12]},{"kind":"supply","key":9,"value":0,"party":5,"data":[1]},{"kind":"supply","key":9,"value":0,"data":[1,2,3,4,5,6,7,8,9,10,11,12]}]})");
     CHECK(s.events.size()==1&&s.events[0].party==4&&s.events[0].data.size()==12&&s.events[0].data[11]==12);   // a short one and one without its player: left out
     Event e;e.kind="supply";e.key=9;e.data.assign(12,0);e.data[0]=150;CHECK(body(e)==R"({"kind":"supply","key":9,"value":0,"data":[150,0,0,0,0,0,0,0,0,0,0,0]})");}
    // Timefall wear (groupwear.h): a player, a durability and 0 or 1; anything else left out. Said without a party.
    {auto w=parse(R"({"format":1,"version":"v","events":[{"kind":"wear","key":9,"value":0,"party":4,"data":[512.5,1]},{"kind":"wear","key":9,"value":0,"party":4,"data":[5]},{"kind":"wear","key":9,"value":0,"data":[5,0]},{"kind":"wear","key":9,"value":0,"party":4,"data":[5,2]},{"kind":"wear","key":9,"value":0,"party":4,"data":[-1,0]}]})");
     CHECK(w.events.size()==1&&w.events[0].party==4&&w.events[0].data==(std::vector<double>{512.5,1}));
     CHECK(body(Event{"wear",9,0,0,{},{512.5,0}})==R"({"kind":"wear","key":9,"value":0,"data":[512.5,0]})");}
    // Mission event timers (ordertimers.h): the server sets the party and the age; four numbers or the entry is left out; said without a party.
    {auto w=parse(R"({"format":1,"version":"v","events":[{"kind":"timer","key":5242887,"value":1,"party":3,"age":2,"data":[7,60,12.5,1]},{"kind":"timer","key":5242887,"value":1,"party":3,"data":[7,60,12.5]},{"kind":"timer","key":5242887,"value":1,"data":[7,60,12.5,1]},{"kind":"timer","key":5242887,"value":1,"party":3,"data":[7,60,12.5,1,0]}]})");
     CHECK(w.events.size()==1&&w.events[0].kind=="timer"&&w.events[0].party==3&&w.events[0].age==2&&w.events[0].data==std::vector<double>({7,60,12.5,1}));
     CHECK(body(Event{"timer",5242887,1,3,{},{7,60,12.5,1}})==R"({"kind":"timer","key":5242887,"value":1,"data":[7,60,12.5,1]})");}
    {unsigned posted=0;std::mutex lock;std::vector<Answer> reads;
     Courier c([](const std::string&){return Result{200,R"({"format":1,"version":"old-1","events":[]})"};},
         [&](const std::string&){std::lock_guard<std::mutex> g(lock);++posted;return Result{400,{}};},[](const std::string&){});
     c.send({Event{"caseready",10,2},Event{"caseready",10,2}});
     std::this_thread::sleep_for(std::chrono::milliseconds(100));reads=c.reads();
     CHECK(std::any_of(reads.begin(),reads.end(),[](auto& a){return a.readyRefused;}));
     std::lock_guard<std::mutex> g(lock);CHECK(posted==1);}
    // Cargo may be switched off and on while playing: its 403 is a policy answer, not an old-server verdict.
    {unsigned posted=0;std::mutex lock;
     Courier c([](const std::string&){return Result{200,R"({"format":1,"version":"new-1","events":[]})"};},
         [&](const std::string&){std::lock_guard<std::mutex> g(lock);return Result{++posted==1?403:200,{}};},[](const std::string&){});
     c.send({Event{"caseready",10,2},Event{"caseready",10,2}});std::this_thread::sleep_for(std::chrono::milliseconds(100));
     auto reads=c.reads();CHECK(std::none_of(reads.begin(),reads.end(),[](auto& a){return a.readyRefused;}));
     std::lock_guard<std::mutex> g(lock);CHECK(posted==2);}
    unsigned f=0;Answer bad;CHECK(delayAfter(bad,f)==FailWaitMs&&delayAfter(a,f)==2000&&f==0);
    std::vector<std::string> posted,since;std::mutex m;
    {
        Courier c([&](const std::string& s){std::lock_guard<std::mutex> g(m);since.push_back(s);return Result{200,R"({"format":1,"version":"e-)"+std::to_string(since.size())+R"(","wait_ms":1000,"events":[]})"};},
                  [&](const std::string& b){std::lock_guard<std::mutex> g(m);posted.push_back(b);return Result{200,R"({"format":1})"};},[](const std::string&){});
        c.send({Event{"mule",1,0},Event{"camp",2,100}});
        std::this_thread::sleep_for(std::chrono::milliseconds(1300));
        auto reads=c.reads();
        std::lock_guard<std::mutex> g(m);
        CHECK(posted.size()==2&&posted[0].find("\"mule\"")!=std::string::npos&&posted[1].find("\"camp\"")!=std::string::npos);
        CHECK(since.size()>=2&&since[0].empty()&&since[1]=="e-1"&&!reads.empty());
    }
    {   // bosslife: a gazer's life share has the gazer bit (1<<52) in its key; it reaches the reader like any event (the reader had dropped the kind)
     auto a=parse(R"({"format":1,"version":"v","events":[{"kind":"bosslife","key":4503599627370496,"value":700},{"kind":"bosslife","key":4503599627370497,"value":1000},{"kind":"bosslife","key":9007199254740991,"value":1},{"kind":"bosslife","key":5,"value":1001},{"kind":"bosslife","key":6,"value":-1},{"kind":"bosslife","key":"x","value":5},{"kind":"mule","key":3,"value":0}]})");
     CHECK(a.read&&a.events.size()==4&&a.events[0].kind=="bosslife"&&a.events[0].key==(int64_t(1)<<52)&&a.events[0].value==700&&a.events[1].key==(int64_t(1)<<52)+1&&a.events[2].key==9007199254740991LL&&a.events[3].kind=="mule");
    }
    if(failures){std::fprintf(stderr,"%u groupevents oracle failures\n",failures);return 1;}
    std::puts("groupevents oracles passed");return 0;
}
