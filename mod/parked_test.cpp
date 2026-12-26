// Vehicles left for the others (parked.h), game-free: the server's answer, the message bodies, the plan (when a
// vehicle this porter left is told, when it comes back, which of the others' are made here and when they go, taking
// one, whose display vehicle is hidden) and the courier with a stand-in for HTTP.
#include "parked.h"
#include "discovery.h"
#include "gamelayout.h"
#include "fakexbox.h"
#include <memory>
#include "../world/json.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include "../common/test_support.h"
using namespace mod::parked;
constexpr uint64_t Me=7,Ann=11,Truck=0x50000,Bike=0x60000;
static Place at(double x,double y,double z=10){Place p;p.position={x,y,z};return p;}
static std::string vehicle(const std::string& id,double x,double y,uint64_t owner=Ann,int kind=2,int64_t area=226){
    return "{\"id\":\""+id+"\",\"kind\":"+std::to_string(kind)+",\"variant\":0,\"paint\":71,\"x\":"+std::to_string(x)+",\"y\":"+std::to_string(y)
          +",\"z\":10,\"rot\":[0,-1,0,1,0,0,0,0,1],\"area\":"+std::to_string(area)+",\"pid\":"+std::to_string(owner)+"}";}
static Answer answer(const std::vector<std::string>& vehicles,const std::vector<std::string>& removed={},bool full=false,bool on=true){
    std::string v,r;for(auto& x:vehicles)v+=(v.empty()?"":",")+x;for(auto& x:removed)r+=(r.empty()?"\"":",\"")+x+"\"";
    auto a=parse("{\"format\":1,\"version\":\"e-1\",\"full\":"+std::string(full?"true":"false")+",\"on\":"+(on?"true":"false")+",\"wait_ms\":3000,\"vehicles\":["+v+"],\"removed\":["+r+"]}");
    CHECK(a.read);return a;}
// The porter at (0, 0), on foot unless riding; own: the places of his vehicles; copies: what the game holds.
static Seen seen(uint64_t riding=0,std::map<uint64_t,Place> own={},std::map<std::string,Copy> copies={},std::array<double,3> porter={0,0,10}){
    Seen s;s.porterKnown=true;s.porter=porter;s.rideKnown=true;s.riding=riding;s.kind=riding==Bike?1:riding?2:0;s.look={0,71};
    s.own=std::move(own);s.copies=std::move(copies);s.area=226;s.me=Me;return s;}
static size_t count(const Step& s,Op op){size_t n=0;for(auto& x:s.say)if(x.op==op)++n;return n;}
static void parsing(){
    auto a=answer({vehicle("y1",1,2),vehicle("y2",3,4,Ann,1),
                   R"({"id":"y3","kind":3,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0,1]})",          // the speed car: skipped
                   R"({"id":"y4","kind":2,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0]})",            // eight numbers
                   R"({"id":"y5","kind":2,"x":1,"y":2,"z":3,"rot":[1,0,0,0,7,0,0,0,1]})",          // not a rotation
                   R"({"id":"","kind":2,"x":1,"y":2,"z":3,"rot":[1,0,0,0,1,0,0,0,1]})"},{"y9"},true);
    CHECK(a.vehicles.size()==2&&a.removed==std::vector<std::string>{"y9"}&&a.full&&a.on&&a.waitMs==3000);
    if(a.vehicles.size()==2){auto& v=a.vehicles[0];
        CHECK(v.id=="y1"&&v.kind==2&&v.look.paint==71&&v.at.position[0]==1&&v.at.position[1]==2&&v.at.rotation[1]==-1&&v.at.rotation[3]==1&&v.area==226&&v.owner==Ann);
        CHECK(a.vehicles[1].kind==1);}
    CHECK(!parse("nope").read&&!parse("{\"format\":2,\"version\":\"x\"}").read);
    unsigned f=0;CHECK(delayAfter(Answer{},f)==FailWaitMs&&delayAfter(Answer{},f)==2*FailWaitMs&&delayAfter(a,f)==3000&&f==0);
    // The bodies the server takes.
    Say p;p.op=Op::Park;p.kind=2;p.look={1,71};p.at=at(1030.5,-490.25,156);p.at.rotation={0,-1,0,1,0,0,0,0,1};p.area=226;p.owner=281474976710657ull;
    auto d=json::parse(body(p));
    CHECK(d.get("op").string()=="park"&&d.get("kind").integer()==2&&d.get("variant").integer()==1&&d.get("paint").integer()==71&&d.get("x").real()==1030.5
          &&d.get("y").real()==-490.25&&d.get("z").real()==156&&d.get("rot").items().size()==9&&d.get("rot").items()[1].real()==-1&&d.get("area").integer()==226
          &&d.get("pid").integer()==281474976710657LL);
    Say t;t.op=Op::Take;t.id="y1";CHECK(json::parse(body(t)).get("op").string()=="take"&&json::parse(body(t)).get("id").string()=="y1");
    t.op=Op::Back;CHECK(json::parse(body(t)).get("op").string()=="back");
}
// This porter's own vehicle: told when he stays out of it, brought back when he gets in again.
static void own(){
    Plan plan;const std::map<uint64_t,Place> here{{Truck,at(5,6)}};
    CHECK(plan.step(seen(Truck,here),1000).say.empty());
    CHECK(plan.wanted()==std::vector<uint64_t>{Truck});
    // A short stop (out and in again within ParkAfterMs) tells nothing.
    CHECK(plan.step(seen(0,here),2000).say.empty());
    CHECK(plan.step(seen(0,here),2000+ParkAfterMs-1).say.empty());
    CHECK(plan.step(seen(Truck,here),2000+ParkAfterMs-1).say.empty());
    CHECK(plan.step(seen(0,here),10000).say.empty());
    // Out long enough: one park, with where the truck stands now and how it looks.
    auto s=plan.step(seen(0,here),10000+ParkAfterMs);
    CHECK(s.say.size()==1&&count(s,Op::Park)==1);
    if(s.say.size()==1){auto& p=s.say[0];CHECK(p.local==Truck&&p.kind==2&&p.look.paint==71&&p.at.position[0]==5&&p.at.position[1]==6&&p.area==226&&p.owner==Me);}
    CHECK(plan.step(seen(0,here),20000).say.empty());   // asked once
    CHECK(plan.answered(Truck,"y1").empty()&&plan.parkedHere()==1);
    // He gets in again: back, once.
    s=plan.step(seen(Truck,here),30000);CHECK(s.say.size()==1&&count(s,Op::Back)==1&&s.say[0].id=="y1");
    CHECK(plan.step(seen(Truck,here),31000).say.empty()&&plan.parkedHere()==0);
    // Left again: a new park; he gets in before the answer: back as soon as it comes.
    plan.step(seen(0,here),40000);s=plan.step(seen(0,here),40000+ParkAfterMs);CHECK(count(s,Op::Park)==1);
    CHECK(plan.step(seen(Truck,here),44000).say.empty());
    auto back=plan.answered(Truck,"y2");CHECK(back.size()==1&&back[0].op==Op::Back&&back[0].id=="y2");
    // Refused (the server's rule off): not asked again until he rides it again.
    plan.step(seen(0,here),50000);s=plan.step(seen(0,here),50000+ParkAfterMs);CHECK(count(s,Op::Park)==1);
    CHECK(plan.answered(Truck,"").empty());CHECK(plan.step(seen(0,here),70000).say.empty());
    plan.step(seen(Truck,here),80000);plan.step(seen(0,here),81000);CHECK(count(plan.step(seen(0,here),81000+ParkAfterMs),Op::Park)==1);
    // A vehicle gone from this world (stored, destroyed) is forgotten, not told.
    Plan gone;gone.step(seen(Bike,{{Bike,at(1,1)}}),1000);gone.step(seen(0,{{Bike,at(1,1)}}),2000);
    CHECK(gone.step(seen(0,{}),2000+ParkAfterMs).say.empty()&&gone.wanted().empty());
    // No conclusion without a read of the ride.
    Plan blind;blind.step(seen(Truck,here),1000);Seen unknown=seen(0,here);unknown.rideKnown=false;
    for(uint64_t t=2000;t<20000;t+=1000)CHECK(blind.step(unknown,t).say.empty());
}
// The others' vehicles: made near him, one at a time, at most MaxCopies; asked again a few times; gone when the server
// says so; taken when he gets in; the owner's display hidden while a copy stands.
static void others(){
    Plan plan;
    plan.take(answer({vehicle("y1",100,0),vehicle("y2",0,NearMetres+50),vehicle("y3",10,10,Me),vehicle("y4",200,0),vehicle("y5",15,0,Ann,2,100),vehicle("y6",150,0,Ann,2,0)},{},true));
    CHECK(plan.listed()==6);
    auto s=plan.step(seen(),1000);
    CHECK(s.make.size()==1&&s.make[0].id=="y1"&&s.hide.empty());   // nearest first; never his own (y3), not y2 (far), not y5 (another map)
    s=plan.step(seen(),1050);CHECK(s.make.size()==1&&s.make[0].id=="y6");   // unknown area (0) is allowed
    s=plan.step(seen(),1100);CHECK(s.make.size()==1&&s.make[0].id=="y4");
    s=plan.step(seen(),1200);CHECK(s.make.empty());
    // y1 appears with an entity: its owner's display is hidden; y6 also appears; y4 never appears: asked again, then given up.
    const std::map<std::string,Copy> one{{"y1",{0xa1,0xe1}},{"y6",{0xa6,0xe6}}};
    s=plan.step(seen(0,{},one),2000);CHECK(s.hide==std::vector<uint64_t>{Ann}&&s.make.empty()&&plan.copies()==2);
    // The actor-backed copies the prompt diagnostic compares with a display vehicle: only made copies of a vehicle the
    // server lists to that owner; nothing for another owner, a copy the game has not made, or a removed copy.
    auto ann=plan.copiesOf(Ann);
    bool sawY1=false,sawY6=false;for(auto& c:ann){sawY1|=c.id=="y1"&&c.kind==2;sawY6|=c.id=="y6"&&c.kind==2;}
    CHECK(ann.size()==2&&sawY1&&sawY6&&plan.copiesOf(Me).empty());
    s=plan.step(seen(0,{},one),1100+AppearMs);CHECK(s.make.size()==1&&s.make[0].id=="y4");
    s=plan.step(seen(0,{},one),1100+2*AppearMs);CHECK(s.make.size()==1&&s.make[0].id=="y4");
    s=plan.step(seen(0,{},one),1100+3*AppearMs);CHECK(s.make.empty());
    for(uint64_t t=1100+4*AppearMs;t<1100+12*AppearMs;t+=AppearMs)CHECK(plan.step(seen(0,{},one),t).make.empty());
    // The server lists y1 and y6 as gone: removed here, and the display is shown again.
    plan.take(answer({},{"y1","y6"}));
    s=plan.step(seen(0,{},one),100000);CHECK(s.remove==std::vector<std::string>{"y1","y6"}&&s.hide.empty());
    CHECK(plan.step(seen(),100100).remove.empty());
    CHECK(plan.copiesOf(Ann).empty());
    // Taking: he gets into a copy; one take; it is his (left, it is told as his); the server's "gone" does not remove it.
    Plan t;t.take(answer({vehicle("y7",30,0)},{},true));
    CHECK(t.step(seen(),1000).make.size()==1);
    const std::map<std::string,Copy> c7{{"y7",{0xa7,Truck}}};
    t.step(seen(0,{},c7),2000);
    s=t.step(seen(Truck,{{Truck,at(30,0)}},c7),3000);CHECK(count(s,Op::Take)==1&&s.say[0].id=="y7"&&s.remove.empty());
    t.take(answer({},{"y7"}));CHECK(t.step(seen(Truck,{{Truck,at(30,0)}},c7),4000).remove.empty());
    t.take(answer({vehicle("y7",30,0)},{},true));CHECK(t.step(seen(Truck,{{Truck,at(30,0)}},c7),4500).make.empty());   // never made again
    t.step(seen(0,{{Truck,at(40,0)}}),5000);s=t.step(seen(0,{{Truck,at(40,0)}}),5000+ParkAfterMs);
    CHECK(count(s,Op::Park)==1&&s.say[0].at.position[0]==40);
    // Removed before it appeared: taken out when it does.
    Plan d;d.take(answer({vehicle("y8",30,0)},{},true));d.step(seen(),1000);d.take(answer({},{"y8"}));
    CHECK(d.step(seen(),1500).remove.empty());
    s=d.step(seen(0,{},{{"y8",{0xa8,0}}}),2000);CHECK(s.remove==std::vector<std::string>{"y8"});
    // A copy the game dropped by itself is not made again.
    Plan v;v.take(answer({vehicle("y9",30,0)},{},true));v.step(seen(),1000);v.step(seen(0,{},{{"y9",{0xa9,0xe9}}}),2000);
    CHECK(v.step(seen(),3000).make.empty());for(uint64_t at2=4000;at2<40000;at2+=1000)CHECK(v.step(seen(),at2).make.empty());
    // Far away: removed, made again when he is near.
    Plan f;f.take(answer({vehicle("yA",30,0)},{},true));f.step(seen(),1000);f.step(seen(0,{},{{"yA",{0xaa,0xea}}}),2000);
    s=f.step(seen(0,{},{{"yA",{0xaa,0xea}}},{FarMetres+100,0,10}),3000);CHECK(s.remove==std::vector<std::string>{"yA"});
    CHECK(f.step(seen(0,{},{},{FarMetres+100,0,10}),4000).make.empty());
    CHECK(f.step(seen(),5000).make.size()==1);
    // At most MaxCopies at once.
    Plan cap;std::vector<std::string> many;for(int i=0;i<int(MaxCopies)+4;++i)many.push_back(vehicle("yc"+std::to_string(i),10+i,0));
    cap.take(answer(many,{},true));size_t asked=0;
    for(uint64_t t2=1000;t2<1000+40*100;t2+=100)asked+=cap.step(seen(),t2).make.size();
    CHECK(asked==MaxCopies);
    // The rule off, or a full read without it: nothing listed, everything goes.
    Plan off;off.take(answer({vehicle("yB",30,0)},{},true));off.step(seen(),1000);off.step(seen(0,{},{{"yB",{0xab,0xeb}}}),2000);
    off.take(answer({},{},true,false));CHECK(off.listed()==0&&off.step(seen(0,{},{{"yB",{0xab,0xeb}}}),3000).remove==std::vector<std::string>{"yB"});
    // A world replaced: nothing of the old one is removed or asked for.
    Plan w;w.take(answer({vehicle("yC",30,0)},{},true));w.step(seen(Truck,{{Truck,at(1,1)}}),1000);w.forget();
    CHECK(w.wanted().empty()&&w.step(seen(),2000).make.size()==1);
}
// Copies the game already holds (a save kept them from an earlier session): followed again while listed; gone when no
// longer listed, unless this porter drove it or sits in it; nothing removed before the server's whole list was read.
static void kept(){
    Plan p;
    const std::map<std::string,Copy> held{{"y1",{0xa1,0xe1,false}},{"yS",{0xa2,0xe2,false}},{"yU",{0xa3,0xe3,true}},{"yR",{0xa4,Truck,false}}};
    auto s=p.step(seen(Truck,{{Truck,at(1,1)}},held),1000);CHECK(s.remove.empty()&&s.make.empty());   // no list read yet
    p.take(answer({vehicle("y1",30,0)},{},true));
    s=p.step(seen(Truck,{{Truck,at(1,1)}},held),2000);
    CHECK(s.make.empty()&&s.remove==std::vector<std::string>{"yS"}&&p.copies()==1&&s.hide==std::vector<uint64_t>{Ann});
    // A listed copy he drove (a save kept it; the take was never told): told now, his, never removed.
    {Plan u;u.take(answer({vehicle("yD",30,0)},{},true));
     auto d=u.step(seen(0,{},{{"yD",{0xad,0xed,true}}}),1000);CHECK(count(d,Op::Take)==1&&d.say[0].id=="yD"&&d.remove.empty()&&d.make.empty());
     CHECK(u.listed()==0&&u.step(seen(0,{},{{"yD",{0xad,0xed,true}}}),2000).say.empty());}
    // y1 is followed: the server's "gone" removes it.
    p.take(answer({},{"y1"}));CHECK(p.step(seen(Truck,{{Truck,at(1,1)}},held),3000).remove==std::vector<std::string>{"y1","yS"});
}
static void follower(){   // the drive glue's real vehicle for one player, from the game's copies (read only)
    const std::map<std::string,Copy> held{{"ydrive-11",{0xa1,0xe1}},{"ydrive-12",{0,0xe2}},{"y1",{0xa3,0xe3}}};
    auto f=followerCopy(held,11);CHECK(f&&f->actor==0xa1&&f->entity==0xe1);
    CHECK(!followerCopy(held,12));   // asked for but not made: no actor
    CHECK(!followerCopy(held,13));   // no copy for that player
    CHECK(!followerCopy(held,0));    // a zero player never names a copy
    CHECK(!followerCopy({{"ydrive-0",{0xa0,0xe0}}},0));
}
// What this game made for itself stands beside the server's vehicles: a job's trike stays while the server lists nothing, and
// one that was ridden and left is not offered to the others. His own truck he left for it is.
static void ownCopies(){
    CHECK(fromServer("y3xK9aBcD012z")&&fromServer("y1")&&!fromServer("yjob-715752-1")&&!fromServer("ydebug-88-2")&&!fromServer("ydrive-201"));
    const std::map<std::string,Copy> held{{"yjob-7-1",{0xa1,Bike}},{"ydebug-7-1",{0xa2,0xe2}},{"ydrive-11",{0xa3,0xe3}},{"y1",{0xa4,0xe4}}};
    Plan plan;plan.take(answer({},{},true));const std::map<uint64_t,Place> places{{Truck,at(5,6)},{Bike,at(8,6)}};
    auto next=[&](uint64_t riding,uint64_t now){auto s=seen(riding,places,held);onlyShared(s);return plan.step(s,now);};
    auto first=seen(Bike,places,held);onlyShared(first);
    CHECK(first.copies.size()==1&&first.copies.count("y1")&&!first.riding&&!first.kind&&first.look.paint==0);
    auto s=next(Truck,1000);CHECK(s.remove==std::vector<std::string>{"y1"});   // the server's own leftover goes, nothing else does
    s=next(Bike,2000);CHECK(s.say.empty()&&plan.wanted()==std::vector<uint64_t>{Truck});   // onto the job's trike: his truck is left behind
    s=next(Bike,2000+ParkAfterMs);CHECK(count(s,Op::Park)==1&&s.say[0].kind==2);
    s=next(0,3000+ParkAfterMs);s=next(0,9000+2*ParkAfterMs);CHECK(s.say.empty()&&plan.wanted()==std::vector<uint64_t>{Truck});   // off the trike: nobody is told of it
    auto lab=seen(0xe2,{},held);onlyShared(lab);CHECK(lab.riding==0xe2);   // one asked for by hand is left to the others like his own
    // What an old save brought back of a job goes, but not from under him; what this run made stays, and so does all that is no job's.
    const std::map<std::string,Copy> after{{"yjob-7-1",{0xa1,Bike,true}},{"yjob-3-4",{0xa5,0xe5,true}},{"yjob-3-5",{0,0}},{"ydebug-7-1",{0xa2,0xe2}},{"ydrive-11",{0xa3,0xe3}},{"y1",{0xa4,0xe4}}};
    CHECK(leftOver(after,{"yjob-7-1"},0)==std::vector<std::string>{"yjob-3-4"}&&leftOver(after,{"yjob-7-1"},0xe5).empty()&&leftOver(after,{},0).size()==2&&leftOver(held,{"yjob-7-1"},0).empty());
    // How a thing stands: rows right, forward, up; level, and on ground that rises.
    const auto is=[](const std::array<float,9>& a,const std::array<float,9>& b){for(size_t i=0;i<9;++i)if(std::fabs(a[i]-b[i])>.001f)return false;return true;};
    CHECK(is(standing(0),{1,0,0,0,1,0,0,0,1})&&is(standing(90),{0,-1,0,1,0,0,0,0,1}));
    CHECK(is(standing(0,1),{1,0,0,0,.7071f,.7071f,0,-.7071f,.7071f})&&is(standing(90,0,1),{0,-.7071f,.7071f,1,0,0,0,.7071f,.7071f}));
    const auto q=standing(200,.4,-.3);for(size_t i=0;i<3;++i)for(size_t k=0;k<3;++k){double d=0;for(size_t n=0;n<3;++n)d+=double(q[i*3+n])*double(q[k*3+n]);CHECK(std::fabs(d-(i==k))<1e-5);}   // three rows of one, each across the others
    CHECK(std::fabs(q[5]/std::hypot(q[3],q[4])-.4)<.001&&q[8]>.8);
}
static void courier(){
    std::vector<std::string> posted;std::mutex m;int reads=0;
    Courier c([&](const std::string&){std::lock_guard<std::mutex> g(m);++reads;
                  return Result{200,"{\"format\":1,\"version\":\"e-2\",\"full\":true,\"wait_ms\":1000,\"vehicles\":["+vehicle("y1",1,2)+"],\"removed\":[]}"};},
              [&](const std::string& b){std::lock_guard<std::mutex> g(m);posted.push_back(b);
                  auto d=json::parse(b);if(d.get("op").string()=="park")return Result{200,"{\"format\":1,\"id\":\"y5\"}"};return Result{409,""};},
              [](const std::string&){});
    Say p;p.op=Op::Park;p.local=Truck;p.kind=2;Say t;t.op=Op::Take;t.id="y1";c.send({p,t});
    for(int i=0;i<100&&c.sent()<2;++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    auto a=c.answered();CHECK(a.size()==1&&a[0].local==Truck&&a[0].id=="y5");
    CHECK(c.lost()==1);
    auto r=c.reads();CHECK(!r.empty()&&r[0].vehicles.size()==1);
    std::lock_guard<std::mutex> g(m);CHECK(posted.size()==2&&json::parse(posted[0]).get("op").string()=="park"&&json::parse(posted[1]).get("op").string()=="take");
}
void arrivals(){   // the debug spawner's new vehicle: new in the unit, with a body, the nearest within 3 m of the asked spot
    const std::array<double,3> asked{100,200,10};
    auto row=[](uint64_t actor,uint64_t entity,std::array<double,3> at,uint32_t flags,uint32_t lod,std::string id){
        UnitActor a;a.actor=actor;a.entity=entity;a.at=at;a.flags=flags;a.lod=lod;a.id=std::move(id);a.readable=true;return a;};
    std::vector<UnitActor> now{row(1,11,{100,200,10},0,2,""),row(2,12,{101,200,10},0,2,""),row(3,0,{100,200.5,10},0,2,""),row(4,14,{100,204,10},0,2,""),row(5,15,{100.5,200,10},0x1000,2,"ydebug-1")};
    auto a=arrival(now,{1},asked);CHECK(a&&a->actor==5);                    // 1 was there before; 3 has no body; 4 is 4 m off
    CHECK(!arrival(now,{1,2,5},asked));                                    // nothing new near
    CHECK(!arrival({row(6,16,{110,200,10},0,2,"")},{},asked));                // new, but 10 m off
    auto bare=arrival(now,{1,2,4,5},asked,false);CHECK(bare&&bare->actor==3&&!arrival(now,{1,2,4,5},asked));   // 3: there, no body yet
}
// The game's save rule (0x2f70020) as this plan can know it: driven, the carrier record +0xc > 0.0f, or a
// validated place strictly below 150 m (3D, squared). An unvalidated place or an unread carrier record is unknown,
// never "not kept".
static void savePersistence(){
    Copy unknown;CHECK(!saveKeeps(unknown,{0,0,10}).has_value());
    Copy driven;driven.used=true;CHECK(saveKeeps(driven,{0,0,10})==true);
    Copy carrier;carrier.carrierKnown=true;carrier.carrierPositive=true;CHECK(saveKeeps(carrier,{0,0,10})==true);
    Copy near;near.atKnown=true;near.at.position={100,0,10};CHECK(saveKeeps(near,{0,0,10})==true);
    Copy far;far.atKnown=true;far.carrierKnown=true;far.at.position={151,0,10};CHECK(saveKeeps(far,{0,0,10})==false);
    Copy high;high.atKnown=true;high.carrierKnown=true;high.at.position={0,0,200};CHECK(saveKeeps(high,{0,0,10})==false);   // 3D, not ground distance
    Copy edge;edge.atKnown=true;edge.carrierKnown=true;edge.at.position={150,0,10};CHECK(saveKeeps(edge,{0,0,10})==false);   // strict <
    Copy farUnknown=far;farUnknown.carrierKnown=false;CHECK(!saveKeeps(farUnknown,{0,0,10}).has_value());   // carrier branch unread
    Copy torn;torn.atKnown=true;torn.carrierKnown=true;torn.at.position={std::nan(""),0,0};CHECK(!saveKeeps(torn,{0,0,10}).has_value());
}
// The runtime says the decision once per copy, and forgets the mark with the world; it never changes the plan's actions.
static void persistenceNote(){
    Plan plan;std::map<std::string,Copy> copies;
    Copy c;c.actor=0xa1;c.entity=0xe1;c.atKnown=true;c.carrierKnown=true;c.at.position={200,0,10};copies["y1"]=c;
    auto countNotes=[](const Step& s){size_t n=0;for(auto& t:s.notes)if(t.find("beyond 150 m")!=std::string::npos)++n;return n;};
    CHECK(countNotes(plan.step(seen(0,{},copies),2000))==1);
    CHECK(countNotes(plan.step(seen(0,{},copies),3000))==0);   // once per copy
    plan.forget();
    CHECK(countNotes(plan.step(seen(0,{},copies),4000))==1);   // the world changed: said again
    Copy used= c;used.used=true;copies["y1"]=used;plan.forget();
    CHECK(countNotes(plan.step(seen(0,{},copies),5000))==0);   // driven: the game keeps it, nothing to say
    Copy carrier=c;carrier.carrierPositive=true;copies["y1"]=carrier;plan.forget();
    CHECK(countNotes(plan.step(seen(0,{},copies),5500))==0);   // carrier +0xc > 0: the game keeps it
    Copy unread=c;unread.atKnown=false;copies["y1"]=unread;plan.forget();
    CHECK(countNotes(plan.step(seen(0,{},copies),6000))==0);   // place not validated: unknown, never claimed
    Copy carrierUnread=c;carrierUnread.carrierKnown=false;copies["y1"]=carrierUnread;plan.forget();
    CHECK(countNotes(plan.step(seen(0,{},copies),7000))==0);   // carrier record unread: the game's branch may keep it
}
// F5: entity actor id (+0x314) must match actor's GameActor::Id (+0x8), never the actor pointer, and must reject
// invalid (0, >= NoActor), sentinel (NoActor), mismatch, unreadable memory and non-finite positions.
static void copyPlace(){
    CHECK(validActorId(1)&&validActorId(0x4005)&&validActorId(mod::game::GameActor::NoActor-1));
    CHECK(!validActorId(0)&&!validActorId(mod::game::GameActor::NoActor)&&!validActorId(mod::game::GameActor::NoActor+1)&&!validActorId(0xffffffffu));
    constexpr uint64_t ActorPtr=0x7ff600001000ull,EntityPtr=0x7ff600004000ull;
    std::map<uint64_t,std::vector<uint8_t>> mem;
    auto put=[&](uint64_t a,const void* src,size_t n){auto& v=mem[a];v.resize(n);std::memcpy(v.data(),src,n);};
    auto put32=[&](uint64_t a,uint32_t v){put(a,&v,4);};
    auto putPos=[&](uint64_t a,double x,double y,double z){double p[3]={x,y,z};put(a,p,24);};
    mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){
        auto it=mem.find(a);if(it==mem.end()||it->second.size()!=n)return false;
        std::memcpy(out,it->second.data(),n);return true;},0x140000000ull);
    // Valid 21-bit actor id matching entity's ActorId at a 64-bit actor pointer (never equal to actor ptr).
    put32(ActorPtr+mod::game::GameActor::Id,0x4005u);
    put32(EntityPtr+mod::game::Entity::ActorId,0x4005u);
    putPos(EntityPtr+mod::game::Entity::Position,12.5,-34.25,56.0);
    Place out;out.position={9,9,9};
    CHECK(readCopyPlace(s,ActorPtr,EntityPtr,out)&&out.position[0]==12.5&&out.position[1]==-34.25&&out.position[2]==56.0);
    // Sentinel NoActor on both actor and entity: equal to each other, still rejected.
    put32(ActorPtr+mod::game::GameActor::Id,mod::game::GameActor::NoActor);
    put32(EntityPtr+mod::game::Entity::ActorId,mod::game::GameActor::NoActor);
    Place keep;keep.position={1,2,3};
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep)&&keep.position[0]==1);
    // Zero id on both: rejected.
    put32(ActorPtr+mod::game::GameActor::Id,0u);
    put32(EntityPtr+mod::game::Entity::ActorId,0u);
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep));
    // Out-of-range id (> 21 bits) on both: rejected.
    put32(ActorPtr+mod::game::GameActor::Id,0x200001u);
    put32(EntityPtr+mod::game::Entity::ActorId,0x200001u);
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep));
    // Valid ids that do not match (reused entity pointer): rejected.
    put32(ActorPtr+mod::game::GameActor::Id,0x4005u);
    put32(EntityPtr+mod::game::Entity::ActorId,0x4006u);
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep));
    // Non-finite position: rejected.
    put32(EntityPtr+mod::game::Entity::ActorId,0x4005u);
    putPos(EntityPtr+mod::game::Entity::Position,std::nan(""),2.0,3.0);
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep));
    // Unreadable actor id or zero pointers: rejected.
    putPos(EntityPtr+mod::game::Entity::Position,1.0,2.0,3.0);
    CHECK(!readCopyPlace(s,0,EntityPtr,keep)&&!readCopyPlace(s,ActorPtr,0,keep));
    mem.erase(ActorPtr+mod::game::GameActor::Id);
    CHECK(!readCopyPlace(s,ActorPtr,EntityPtr,keep));
}
// F5: the exact 0x2f70020 classification over the probe's actors, including the unknown cases.
static void persistCensusCheck(){
    UnitActor a;a.actor=0x4001;a.readable=true;a.live=true;a.releasePending=false;a.flags=0x1000;a.at={10,0,0};
    a.carrier.read=mod::vehicleextra::CarrierRead::Known;a.carrier.usedPositive=true;
    auto r=persistRow(2,a,true,{0,0,0});
    CHECK(r.keep==mod::vehicleextra::PersistKeep::CarrierUsed&&r.distanceKnown&&r.squaredDistanceM2==100.0f);
    a.carrier.read=mod::vehicleextra::CarrierRead::Absent;a.at={100,0,0};
    CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Near);
    a.at={150,0,0};CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Drop);   // strict
    a.at={151,0,0};a.carrier.read=mod::vehicleextra::CarrierRead::Unknown;
    CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Unknown);
    a.carrier.read=mod::vehicleextra::CarrierRead::Absent;
    CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Drop);
    a.flags=0x80000000u|0x1000u;CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Driven);
    a.flags=0x800u;CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Always);
    a.flags=0x1800u;CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Always);
    a.flags=0x1000u;a.live=false;CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Drop);
    a.live=true;a.releasePending=true;CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Drop);
    a.releasePending=false;CHECK(persistRow(2,a,false,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Unknown);
    auto census=persistCensus({a,a},2,true,{0,0,0});
    a.releasePending.reset();CHECK(persistRow(2,a,true,{0,0,0}).keep==mod::vehicleextra::PersistKeep::Unknown);
    CHECK(census.size()==2&&census[0].kind==2&&census[1].keep==mod::vehicleextra::PersistKeep::Drop);
}
// The game code of the vehicle requests: the Xbox app's own bytes are accepted there, the pinned build's are not (the unit kind call
// sits 8 bytes into the Xbox function: the map's site hint), and the pinned build's own pins are unchanged.
void requestCodePins(){
    namespace fx=mod::fakexbox;
    const std::vector<fx::Site> hint={{0x2f654f6,0x34eea88,15}};
    const auto& table=mod::parked::requestCode();
    CHECK(table.size()==5);
    auto x=std::make_unique<fx::Image>(hint);x->put(table);
    for(const auto& p:table)CHECK(mod::codepins::differs(x->sampler,p).empty());
    auto steam=std::make_unique<fx::Image>(hint);for(auto p:table){p.builds.clear();steam->put(p);}
    for(const auto& p:table){   // the pinned build's bytes pass where the Xbox app's are the same (the unit kind call, the engine strings)
        const bool same=p.builds.empty()||std::string(p.name)=="vehicle request unit kind";CHECK(mod::codepins::differs(steam->sampler,p).empty()==same);}
    CHECK(mod::parked::verifyRequestCode(x->sampler).empty());CHECK(!mod::parked::verifyRequestCode(steam->sampler).empty());
    for(size_t i=0;i<table.size();++i){auto one=std::make_unique<fx::Image>(hint);one->put(table);
        const auto& p=table[i];one->mem[one->build(p.rva)+(p.rva==0x2f654f6?1:0)+1]^=1;CHECK(!mod::codepins::differs(one->sampler,p).empty());}
}
int main(){
    requestCodePins();parsing();own();others();kept();follower();ownCopies();courier();arrivals();savePersistence();persistenceNote();copyPlace();persistCensusCheck();
    if(failures){std::fprintf(stderr,"%u parked oracle failures\n",failures);return 1;}
    std::puts("parked oracles passed");return 0;
}
