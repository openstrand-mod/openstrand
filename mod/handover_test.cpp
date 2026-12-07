// Cargo handed to another player (handover.h), without a game: two or three Desks with stand-in loads against the
// server's own Store (../world/handover.h). Which item (the hand first, never an order's case), whom (the nearest shown
// player within reach), the messages and answers, and whole hand-overs: done once; both keys at the same moment; the
// giver's game gone after the accept (void, he keeps it); his release too late after the item left his load (it comes
// back); the taker's game gone and started again (made at its start); a Give that makes nothing (set down at his feet,
// else left on the server); a removal the game never does (nothing handed over). Every run ends with exactly one item.
#include "handover.h"
#include "../world/handover.h"
#include <chrono>
#include <cstdio>
#include <thread>
using namespace mod::handover;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"handover oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
constexpr uint32_t Resins=0x782598d,Order=0x1234;
static mod::cargo::Record record(uint32_t index,uint32_t hash,uint8_t where=mod::cargo::OnPorter,uint8_t kind=mod::cargo::SharedKind,uint64_t mission=0){
    mod::cargo::Record r;r.index=index;r.hash=hash;r.state=uint32_t(where)<<8|kind;r.mission=mission;return r;}
struct Server {
    world::handover::Store store;uint64_t ms=1800000000000ull;unsigned ids=0;bool down=false;
    int64_t now() const {return int64_t(ms/1000);}
    Reply post(const world::handover::Who& who,const Say& s){
        if(down)return reply(s,0,"");
        auto a=store.say(who,json::parse(body(s)),now(),[&]{return "h"+std::to_string(++ids);});
        return reply(s,a.status,a.body.dump());}
    Answer read(const world::handover::Who& who){return down?Answer{}:parse(store.read(who,now(),true).dump());}
};
struct Game {
    std::string name;uint64_t relay;Desk desk;std::vector<mod::cargo::Record> records;std::array<double,3> at;uint32_t nextIndex=100;
    bool removes=true,gives=true,drops=true,online=true;std::vector<std::u16string> lines;std::vector<Act> acts;
    Game(std::string n,uint64_t r,std::array<double,3> a):name(n),relay(r),desk(r,n+"1"),at(a){}
    world::handover::Who who() const {world::handover::Who w;w.id="id-"+name;w.name=name;w.relay=relay;return w;}
    unsigned count(uint32_t hash,uint8_t where=mod::cargo::OnPorter) const {unsigned n=0;for(auto& r:records)n+=r.hash==hash&&mod::cargo::location(r)==where;return n;}
    bool said(const std::u16string& part) const {for(auto& l:lines)if(l.find(part)!=std::u16string::npos)return true;return false;}
    void handle(Server& s,Step st){
        for(auto& l:st.lines)lines.push_back(l);
        for(auto& a:st.act){acts.push_back(a);
            if(a.kind==Act::Remove&&removes){for(auto it=records.begin();it!=records.end();++it)if(it->index==a.index){records.erase(it);break;}}
            else if(a.kind==Act::Give&&gives)records.push_back(record(nextIndex++,a.hash));
            else if(a.kind==Act::Drop&&drops)records.push_back(record(nextIndex++,a.hash,mod::cargo::InWorld));}
        for(auto& say:st.say){
            if(!online)continue;   // the game is gone: nothing reaches the server
            desk.answered(s.post(who(),say),s.ms);}
    }
    void pump(Server& s){if(!online)return;handle(s,desk.step(records,at,1,s.ms));desk.read(s.read(who()),s.ms);handle(s,desk.step(records,at,1,s.ms));}
    void press(Server& s,std::vector<Game*> others){
        std::vector<Near> near;for(auto* o:others)near.push_back({o->relay,o->at,true,o->name});
        handle(s,desk.press(choose(std::nullopt,records),nearest(at,near),at,1,s.ms));}
    size_t actsOf(Act::Kind k) const {size_t n=0;for(auto& a:acts)n+=a.kind==k;return n;}
    void pressCarried(Server& s,std::vector<Game*> others,const std::vector<mod::carry::Item>& carried){
        std::vector<Near> near;for(auto* o:others)near.push_back({o->relay,o->at,true,o->name});
        handle(s,desk.press(choose(carried,records),nearest(at,near),at,1,s.ms));}
    bool has(uint32_t index) const {for(auto& r:records)if(r.index==index)return true;return false;}
};
static void run(Server& s,std::vector<Game*> games,unsigned steps,uint64_t stepMs=250){for(unsigned i=0;i<steps;++i){s.ms+=stepMs;for(auto* g:games)g->pump(s);}}
static void choosing(){
    // The hand first, then the top of the back (last column, highest level), then anything else; never an order's case,
    // story cargo or gear; what carry_visual cannot read falls back to the records on the porter.
    std::vector<mod::cargo::Record> recs={record(1,11),record(2,12),record(3,13),record(4,Order,mod::cargo::OnPorter,mod::cargo::SharedKind,77),record(5,15,mod::cargo::OnPorter,5),record(6,16,mod::cargo::InWorld)};
    auto item=[](uint32_t index,uint8_t slot,uint8_t column,uint8_t level){mod::carry::Item i;i.index=index;i.slot=slot;i.column=column;i.level=level;return i;};
    auto c=choose(std::vector<mod::carry::Item>{item(1,1,0,0),item(2,1,1,1),item(3,7,0,0)},recs);CHECK(!c.refused&&c.index==3&&c.hash==13);
    c=choose(std::vector<mod::carry::Item>{item(1,1,0,0),item(2,1,1,1),item(3,1,1,0)},recs);CHECK(!c.refused&&c.index==2);
    c=choose(std::vector<mod::carry::Item>{item(4,7,0,0)},recs);CHECK(c.refused&&std::string(c.refused).find("order")!=std::string::npos);
    c=choose(std::vector<mod::carry::Item>{item(4,7,0,0),item(1,1,0,0)},recs);CHECK(!c.refused&&c.index==1);
    c=choose(std::vector<mod::carry::Item>{item(5,1,0,0)},recs);CHECK(c.refused);
    c=choose(std::vector<mod::carry::Item>{item(6,1,0,0),item(2,14,0,0)},recs);CHECK(c.refused);   // a record in the world; a gear slot
    c=choose(std::vector<mod::carry::Item>{},recs);CHECK(c.refused&&std::string(c.refused)=="You carry no cargo to hand over.");
    c=choose(std::nullopt,recs);CHECK(!c.refused&&c.index==3);
    // His own gear: a weapon, a PCC, a ladder or a climbing anchor, from the back, an arm, the waist or a carrier; not from
    // a hand, not when the carrier chain is not readable, and no other gear (an item, equipment, unknown). The kinds are
    // the live census's: ladders and PCCs 1 (MainWeapon), weapons 2 (SubWeapon), 1 or 0.
    auto gear=[](uint32_t index,uint32_t hash,uint8_t type,uint8_t kind=mod::cargo::KindNormal){
        auto r=record(index,hash,mod::cargo::OnPorter,kind);r.caseType=type;return r;};
    std::vector<mod::cargo::Record> kit={gear(21,31,mod::cargo::CaseLadder,mod::cargo::KindMainWeapon),gear(22,32,mod::cargo::CaseItem),
                                         gear(23,33,mod::cargo::CaseWeapon,mod::cargo::KindSubWeapon),gear(24,34,mod::cargo::CaseMachine,mod::cargo::KindMainWeapon),
                                         gear(25,35,mod::cargo::CaseRope),gear(26,36,mod::cargo::NoCase),gear(27,37,mod::cargo::CaseEquipment),
                                         gear(29,39,mod::cargo::CaseWeapon),gear(30,40,mod::cargo::CaseWeapon,mod::cargo::KindMainWeapon),
                                         gear(41,51,mod::cargo::CaseWeapon,3),gear(42,52,4,6)};
    CHECK(equipment(mod::cargo::CaseLadder)&&equipment(mod::cargo::CaseWeapon)&&equipment(mod::cargo::CaseMachine)&&equipment(mod::cargo::CaseRope));
    CHECK(!equipment(mod::cargo::CaseItem)&&!equipment(mod::cargo::CaseEquipment)&&!equipment(mod::cargo::NoCase)&&!equipment(0));
    for(uint32_t i:{21u,23u,24u,25u,29u,30u})for(uint8_t slot:{1,2,5,8,9}){
        c=choose(std::vector<mod::carry::Item>{item(i,slot,0,0)},kit);CHECK(!c.refused&&c.index==i&&c.gear);}
    c=choose(std::vector<mod::carry::Item>{item(22,1,0,0)},kit);CHECK(c.refused&&std::string(c.refused).find("stays with you")!=std::string::npos);
    c=choose(std::vector<mod::carry::Item>{item(26,1,0,0)},kit);CHECK(c.refused);
    c=choose(std::vector<mod::carry::Item>{item(27,1,0,0)},kit);CHECK(c.refused);
    c=choose(std::vector<mod::carry::Item>{item(41,1,0,0)},kit);CHECK(c.refused&&std::string(c.refused)=="This cargo cannot be handed over.");   // kind 3 (an item)
    c=choose(std::vector<mod::carry::Item>{item(42,1,0,0)},kit);CHECK(c.refused&&std::string(c.refused)=="This cargo cannot be handed over.");   // kind 6 (equipment)
    c=choose(std::vector<mod::carry::Item>{item(21,6,0,0)},kit);CHECK(c.refused&&std::string(c.refused).find("on your back")!=std::string::npos);   // in a hand
    c=choose(std::vector<mod::carry::Item>{item(23,7,0,0)},kit);CHECK(c.refused);
    c=choose(std::vector<mod::carry::Item>{item(23,10,0,0)},kit);CHECK(c.refused&&std::string(c.refused)=="You carry no cargo to hand over.");   // a weapon slot: not cargo
    c=choose(std::nullopt,kit);CHECK(c.refused);   // where it is is not known
    c=choose(std::vector<mod::carry::Item>{item(22,1,0,1),item(21,1,0,0),item(3,7,0,0)},[&]{auto v=kit;v.push_back(record(3,13));return v;}());
    CHECK(!c.refused&&c.index==3&&!c.gear);   // the hand's cargo first
    c=choose(std::vector<mod::carry::Item>{item(22,1,0,1),item(21,1,0,0)},kit);CHECK(!c.refused&&c.index==21&&c.gear);   // under the refused item
    auto order=gear(28,38,mod::cargo::CaseLadder);order.mission=5;c=choose(std::vector<mod::carry::Item>{item(28,1,0,0)},std::vector<mod::cargo::Record>{order});
    CHECK(c.refused&&std::string(c.refused).find("order")!=std::string::npos);
    // Whom: the nearest shown player within reach.
    std::vector<Near> near={{2,{3,0,0},true,"Bob"},{3,{1,0,0},false,"Cee"},{4,{2,0,0},true,"Dee"},{5,{4.5,0,0},true,"Eve"}};
    auto n=nearest({0,0,0},near);CHECK(n&&n->id==4&&n->name=="Dee");
    CHECK(!nearest({0,0,0},{{5,{4.5,0,0},true,"Eve"}}));
}
static void wire(){
    Say o;o.op=Op::Offer;o.ref="ann1";o.to=2;o.me=1;o.hash=7;o.at={1,2,3};o.area=4;
    CHECK(body(o)==R"({"op":"offer","ref":"ann1","to":"0000000000000002","me":"0000000000000001","hash":7,"x":1,"y":2,"z":3,"area":4})");
    Say a;a.op=Op::Accept;a.id="hX";a.me=2;a.at={1,2,3};a.area=4;
    CHECK(body(a)==R"({"op":"accept","id":"hX","me":"0000000000000002","x":1,"y":2,"z":3,"area":4})");
    Say r;r.op=Op::Released;r.id="hX";CHECK(body(r)==R"({"op":"released","id":"hX"})");
    auto ans=parse(R"({"format":1,"on":true,"wait_ms":500,"mine":[{"id":"h1","state":"open","hash":7,"ref":"ann1","to":"0000000000000002","x":1,"y":2,"z":3,"area":4},
        {"id":"","state":"open","hash":7,"x":1,"y":2,"z":3}],"forme":[{"id":"h2","state":"released","hash":9,"from":"Ann","x":1,"y":2,"z":3},{"id":"h3","state":"open","hash":0,"x":1,"y":2,"z":3}]})");
    CHECK(ans.read&&ans.waitMs==500&&ans.mine.size()==1&&ans.forme.size()==1);
    if(ans.mine.size()==1)CHECK(ans.mine[0].to==2&&ans.mine[0].ref=="ann1"&&ans.mine[0].area==4);
    CHECK(!parse("{").read&&!parse(R"({"format":2})").read);
    auto rep=reply(r,409,R"({"format":1,"id":"hX","state":"void"})");CHECK(rep.status==409&&rep.state=="void"&&rep.id=="hX");
}
// Ann hands Bob her crate; Cee, near too, is not offered it.
static void whole(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0}),cee("Cee",3,{0,3,0});
    ann.records={record(5,Resins),record(6,Order,mod::cargo::OnPorter,mod::cargo::SharedKind,77)};
    ann.press(s,{&bob,&cee});
    CHECK(ann.said(u"You offer Bob your cargo."));
    run(s,{&ann,&bob,&cee},2);
    CHECK(bob.said(u"Ann offers you cargo: press H to take it.")&&!cee.said(u"offers you cargo"));
    bob.press(s,{&ann,&cee});
    run(s,{&ann,&bob,&cee},6);
    CHECK(ann.count(Resins)==0&&bob.count(Resins,mod::cargo::InWorld)==1&&cee.count(Resins)==0&&cee.count(Resins,mod::cargo::InWorld)==0&&ann.count(Order)==1);   // at his feet
    CHECK(ann.desk.counts().handed==1&&bob.desk.counts().received==1&&ann.said(u"You handed your cargo to Bob.")&&bob.said(u"You took Ann's cargo."));
    CHECK(ann.actsOf(Act::Remove)==1&&bob.actsOf(Act::Drop)==1&&bob.actsOf(Act::Give)==0&&!ann.desk.busy()&&!bob.desk.busy());
    // Ann's order case is refused; with nothing else on her, nothing is offered.
    ann.press(s,{&bob});CHECK(ann.said(u"An order's cargo stays with its porter")&&ann.desk.counts().offered==1);
    // Nobody in reach.
    Game far("Far",4,{0,0,0});far.records={record(1,Resins)};Game away("Away",5,{50,0,0});
    far.press(s,{&away});CHECK(far.said(u"Nobody is near enough")&&far.desk.counts().offered==0);
}
// Ann takes it back at the moment Bob takes it: the server's order decides, and there is one item either way.
static void together(){
    for(int bobFirst=0;bobFirst<2;++bobFirst){
        Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};
        ann.press(s,{&bob});run(s,{&ann,&bob},2);
        // Both keys before either game hears from the server: the steps reach it in this order.
        auto b=bob.desk.press(Choice{},std::nullopt,bob.at,1,s.ms);auto a=ann.desk.press(choose(std::nullopt,ann.records),std::nullopt,ann.at,1,s.ms);
        if(bobFirst){bob.handle(s,b);ann.handle(s,a);}else{ann.handle(s,a);bob.handle(s,b);}
        run(s,{&ann,&bob},8);
        CHECK(ann.count(Resins)+bob.count(Resins,mod::cargo::InWorld)==1);
        CHECK(bobFirst?bob.count(Resins,mod::cargo::InWorld)==1&&ann.said(u"Bob took it first."):ann.count(Resins)==1&&ann.said(u"You keep your cargo.")&&bob.said(u"offer has ended"));
        CHECK(!ann.desk.busy()&&!bob.desk.busy());
    }
}
// Ann's game is gone after Bob accepted: void; she keeps her crate when it comes back, Bob is told.
static void giverGone(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};
    ann.press(s,{&bob});run(s,{&ann,&bob},2);
    ann.online=false;bob.press(s,{&ann});
    run(s,{&ann,&bob},4);s.ms+=uint64_t(world::handover::AcceptedSeconds+1)*1000;run(s,{&ann,&bob},2);
    CHECK(bob.said(u"Ann could not hand the cargo over.")&&bob.count(Resins)==0);
    ann.online=true;run(s,{&ann,&bob},4);
    CHECK(ann.count(Resins)==1&&ann.said(u"Bob did not take it: you keep your cargo.")&&ann.actsOf(Act::Remove)==0);
}
// The item left Ann's load but her release reached the server only after the hand-over went void: it comes back to her.
static void releaseLate(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};
    ann.press(s,{&bob});run(s,{&ann,&bob},2);bob.press(s,{&ann});
    // Ann's game hears the accept and removes the crate; then the server is out of reach for her for a while.
    bob.pump(s);s.ms+=250;ann.handle(s,ann.desk.step(ann.records,ann.at,1,s.ms));ann.desk.read(s.read(ann.who()),s.ms);ann.handle(s,ann.desk.step(ann.records,ann.at,1,s.ms));
    CHECK(ann.actsOf(Act::Remove)==1);
    s.down=true;s.ms+=250;ann.handle(s,ann.desk.step(ann.records,ann.at,1,s.ms));   // her release: not reached
    s.ms+=uint64_t(world::handover::AcceptedSeconds+1)*1000;s.down=false;
    run(s,{&ann,&bob},40);
    CHECK(ann.count(Resins,mod::cargo::InWorld)==1&&bob.count(Resins,mod::cargo::InWorld)==0&&ann.desk.counts().restored==1&&bob.said(u"Ann could not hand the cargo over."));
    CHECK(!ann.desk.busy()&&!bob.desk.busy());
}
// Bob's game is gone after he accepted; Ann released; his game starts again and makes it then, once.
static void takerGone(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};
    ann.press(s,{&bob});run(s,{&ann,&bob},2);bob.press(s,{&ann});bob.pump(s);bob.online=false;
    run(s,{&ann,&bob},6);CHECK(ann.count(Resins)==0&&ann.desk.counts().handed==1);
    Game bob2("Bob",2,{40,0,0});   // a new run of his mod, far from Ann now
    run(s,{&ann,&bob2},4);run(s,{&ann,&bob2},4);
    CHECK(bob2.count(Resins,mod::cargo::InWorld)==1&&bob2.actsOf(Act::Drop)==1&&bob2.desk.counts().received==1);
    const world::handover::Offer* o=nullptr;for(int i=1;i<=int(s.ids)&&!o;++i)o=s.store.find("h"+std::to_string(i));
    CHECK(o&&o->state==world::handover::State::Done);
}
// The crate is set down at his feet (never the game's give: live, it made the item off the porter); when that makes
// nothing, it stays on the server.
static void giveFails(){
    for(int drops=1;drops>=0;--drops){
        Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};bob.gives=false;bob.drops=drops;
        ann.press(s,{&bob});run(s,{&ann,&bob},2);bob.press(s,{&ann});
        run(s,{&ann,&bob},(GiveWaitMs*2+4000)/250);
        CHECK(ann.count(Resins)==0&&bob.actsOf(Act::Give)==0&&bob.actsOf(Act::Drop)==1);
        if(drops)CHECK(bob.count(Resins,mod::cargo::InWorld)==1&&bob.desk.counts().received==1);
        else{CHECK(bob.desk.counts().received==0&&bob.said(u"it waits for you on the server"));
             const world::handover::Offer* o=s.store.find("h1");CHECK(o&&o->state==world::handover::State::Released);}
    }
}
// The game never removes the offered crate: nothing is handed over, Ann keeps it, Bob gets nothing.
static void removeFails(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};ann.removes=false;
    ann.press(s,{&bob});run(s,{&ann,&bob},2);bob.press(s,{&ann});
    run(s,{&ann,&bob},(RemoveWaitMs+3000)/250);
    CHECK(ann.count(Resins)==1&&bob.count(Resins)==0&&bob.actsOf(Act::Give)==0&&bob.said(u"Ann could not hand the cargo over."));
}
// A released hand-over read twice before the crate appears: made once. The item set down while offered: the offer ends.
static void once(){
    Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={record(5,Resins)};bob.gives=false;bob.drops=false;
    ann.press(s,{&bob});run(s,{&ann,&bob},2);bob.press(s,{&ann});run(s,{&ann,&bob},6);
    CHECK(bob.actsOf(Act::Drop)==1);
    Server t;Game cid("Cid",1,{0,0,0}),dee("Dee",2,{2,0,0});cid.records={record(5,Resins)};
    cid.press(t,{&dee});run(t,{&cid,&dee},2);
    cid.records[0]=record(5,Resins,mod::cargo::InWorld);run(t,{&cid,&dee},4);
    const world::handover::Offer* o=t.store.find("h1");CHECK(o&&o->state==world::handover::State::Withdrawn);
    dee.press(t,{&cid});run(t,{&cid,&dee},4);CHECK(dee.count(Resins)==0&&cid.actsOf(Act::Remove)==0);
}
// The courier: steps in order, each answered, and a read right after them.
static void courier(){
    std::mutex m;std::vector<std::string> posted;int gets=0;
    {
        Courier c([&]{std::lock_guard<std::mutex> g(m);++gets;return Result{200,R"({"format":1,"on":true,"wait_ms":60000,"mine":[],"forme":[]})"};},
                  [&](const std::string& b){std::lock_guard<std::mutex> g(m);posted.push_back(b);return Result{posted.size()==1?200:0,R"({"format":1,"id":"h1","state":"open"})"};});
        Say a;a.op=Op::Withdraw;a.id="h1";Say b;b.op=Op::Released;b.id="h1";c.send({a,b});
        std::vector<Reply> got;std::vector<Answer> reads;
        for(int i=0;i<200&&(got.size()<2||reads.empty());++i){std::this_thread::sleep_for(std::chrono::milliseconds(5));for(auto& r:c.replies())got.push_back(r);for(auto& r:c.reads())reads.push_back(r);}
        CHECK(got.size()==2&&!reads.empty());   // a read after the steps (and one at the start when it came first)
        if(got.size()==2)CHECK(got[0].say.op==Op::Withdraw&&got[0].status==200&&got[0].state=="open"&&got[1].say.op==Op::Released&&got[1].status==0);
        CHECK(c.sent()==2);
    }
    CHECK(posted.size()==2&&posted[0]==R"({"op":"withdraw","id":"h1"})");
}
// Gear: Ann's ladder on her back (record 5) and another in her hand (record 9, the same item). The one offered is the
// one taken out of her load; when it is not found as offered (moved, or her mod started again), nothing is taken and
// nothing handed over: never the other ladder.
static void gear(){
    const uint32_t Ladder=0x5a5a;
    auto ladder=[&](uint32_t index){auto r=record(index,Ladder,mod::cargo::OnPorter,mod::cargo::KindMainWeapon);r.caseType=mod::cargo::CaseLadder;return r;};   // a live ladder's kind
    auto item=[](uint32_t index,uint8_t slot){mod::carry::Item i;i.index=index;i.slot=slot;return i;};
    {   Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={ladder(5),ladder(9)};
        ann.pressCarried(s,{&bob},{item(9,6),item(5,1)});CHECK(ann.said(u"You offer Bob your cargo."));
        run(s,{&ann,&bob},2);bob.press(s,{&ann});run(s,{&ann,&bob},6);
        CHECK(!ann.has(5)&&ann.has(9)&&bob.count(Ladder,mod::cargo::InWorld)==1&&ann.desk.counts().handed==1&&bob.desk.counts().received==1);}
    {   Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={ladder(5),ladder(9)};
        ann.pressCarried(s,{&bob},{item(9,6),item(5,1)});run(s,{&ann,&bob},2);
        bob.press(s,{&ann});bob.pump(s);s.ms+=250;
        ann.handle(s,ann.desk.step(ann.records,ann.at,1,s.ms));ann.desk.read(s.read(ann.who()),s.ms);   // she hears the accept
        ann.records[0].index=7;   // and the offered ladder's record has moved
        ann.handle(s,ann.desk.step(ann.records,ann.at,1,s.ms));run(s,{&ann,&bob},8);
        CHECK(ann.count(Ladder)==2&&ann.has(9)&&ann.actsOf(Act::Remove)==0&&bob.count(Ladder,mod::cargo::InWorld)==0&&bob.said(u"Ann could not hand the cargo over."));}
    {   Server s;Game ann("Ann",1,{0,0,0}),bob("Bob",2,{2,0,0});ann.records={ladder(5),ladder(9)};
        ann.pressCarried(s,{&bob},{item(9,6),item(5,1)});run(s,{&ann,&bob},2);
        ann.online=false;bob.press(s,{&ann});bob.pump(s);
        Game ann2("Ann",1,{0,0,0});ann2.records={ladder(5),ladder(9)};   // her mod started again: the offer's record is not known
        run(s,{&ann2,&bob},10);
        CHECK(ann2.count(Ladder)==2&&ann2.actsOf(Act::Remove)==0&&bob.count(Ladder,mod::cargo::InWorld)==0&&ann2.desk.counts().handed==0);}
}
int main(){
    courier();choosing();wire();whole();together();giverGone();releaseLate();takerGone();giveFails();removeFails();once();gear();
    if(failures){std::fprintf(stderr,"%u handover oracle failures\n",failures);return 1;}
    std::puts("handover tests passed");return 0;
}
