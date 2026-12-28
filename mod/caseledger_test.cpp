// The case ledger's mod core (caseledger.h), without a game: the answers and request bodies, every row of the
// convergence table, reserve on approach and the veto, the instant pick-up report and the staged-menu rule, the 409
// correction (a loser's copy removed, who has it said), two porters racing for one case against a small ledger, load
// detection and hello (nothing else reported until its answer is applied), absence of what was made for the ledger
// (a mirror is never reported back), set-downs, vanished cases, and life. A tiny game stands in for the records: it makes
// what the core asks for and removes what it deletes.
#include <optional>
#include "caseledger.h"
#include "worldpost.h"
#include "../world/cases.h"
#include "../world/json.h"
#include <cmath>
#include <cstdio>
#include <map>
#include "../common/test_support.h"
using namespace mod::caseledger;
using mod::cargo::Record;

constexpr uint32_t Crate=77, Other=88;
static std::string cj(const std::string& id,const std::string& where,const std::string& holder,double x,double y,double z,
                      uint32_t hash=Crate,const std::string& lease="",int64_t changed=1,int64_t until=0,float amount=0){
    return R"({"id":")"+id+R"(","hash":)"+std::to_string(int64_t(hash))+R"(,"where":")"+where+R"(","holder":")"+holder+(holder.empty()?std::string():R"(","holder_name":")"+holder)+R"(","x":)"+std::to_string(x)+
           R"(,"y":)"+std::to_string(y)+R"(,"z":)"+std::to_string(z)+R"(,"area":226,"lease":")"+lease+R"(","until":)"+std::to_string(until)+
           R"(,"changed":)"+std::to_string(changed)+R"(,"amount":)"+std::to_string(amount)+R"(,"life":[1,0.5]})";
}
static std::string feedOf(const std::vector<std::string>& cases,const std::string& removed="",bool full=false){
    std::string s=R"({"format":1,"version":"v1","full":)"+std::string(full?"true":"false")+R"(,"on":true,"wait_ms":3000,"cases":[)";
    for(size_t i=0;i<cases.size();++i)s+=(i?",":"")+cases[i];
    return s+R"(],"removed":[)"+removed+"]}";
}
static std::string okOf(const std::string& c){return R"({"format":1,"case":)"+c+"}";}
// A case as the server sends it with its custodian (mule, post: the account whose game reported the MULE).
static std::string custody(const std::string& c,const std::string& who){return c.substr(0,c.size()-1)+R"(,"custodian":")"+who+R"("})";}
static std::string existingOf(const std::string& c){return R"({"format":1,"existing":true,"case":)"+c+"}";}   // a make that found its case already there
static std::string movedOf(const std::string& c){return R"({"format":1,"code":"moved","case":)"+c+"}";}
static std::string noAnswers(){return R"({"format":1,"answers":[]})";}

// The game, as far as the core can tell: records, a porter, a clock, and what the core's actions do to them.
struct Game {
    Core core; std::string me; std::vector<Record> rs; uint64_t now=10000, nextSlot=0x1000; uint32_t nextIndex=1; Menu menu=Menu::Closed;
    std::array<double,3> porter{0,0,0}; int64_t area=226; uint64_t world=0x5000, loads=0; bool refuseAdd=false, applyActions=true, intoPost=false;
    std::set<uint8_t> fullPlaces;   // places on Sam with no room
    std::map<uint32_t,bool> vetoed; std::vector<std::string> notices, logs; std::vector<Action> actions;
    std::map<uint64_t,Mission> missions;   // the orders with a row under way in this game
    std::set<uint64_t> completed;
    std::vector<Tick::MuleAt> mules; std::vector<Tick::PostAt> posts, lockers; std::vector<std::array<double,3>> others;
    uint32_t job=0; int64_t start=0; uint64_t turn=1; std::map<uint64_t,uint32_t> crates; std::set<uint32_t> coming;   // the run of a job he is in (when he began it himself); the crates this game made for it, by their number, and those it has asked for
    explicit Game(std::string who,Config c=Config{}):core(c),me(std::move(who)){}
    uint64_t add(uint32_t hash,uint8_t kind,uint8_t loc,double x,double y,double z){
        Record r;r.slot=nextSlot++;r.index=nextIndex++;r.hash=hash;r.state=uint32_t(loc)<<8|kind;r.position={x,y,z};r.life[0]=1;r.life[1]=0.5f;
        if(loc==2){r.carrier=mod::cargo::CarrierPlayer;r.carrierId=0;}
        rs.push_back(r);return r.slot;}
    void story(uint64_t slot,const Action& a){if(a.unit<0)return;Record* r=rec(slot);r->mission=a.mission;r->unit=uint8_t(a.unit);r->item=a.item;r->type=a.type;r->flags=1u<<20;}
    Record* rec(uint64_t slot){for(auto& r:rs)if(r.slot==slot)return &r;return nullptr;}
    Record* hashed(uint32_t hash,int loc=-1){for(auto& r:rs)if(r.hash==hash&&(loc<0||mod::cargo::location(r)==loc))return &r;return nullptr;}
    size_t count(uint32_t hash){size_t n=0;for(auto& r:rs)if(r.hash==hash)++n;return n;}
    void set(uint64_t slot,uint8_t loc,double x,double y,double z){Record* r=rec(slot);r->state=(r->state&0xff)|uint32_t(loc)<<8;r->position={x,y,z};r->carrier=loc==2?mod::cargo::CarrierPlayer:0;r->carrierId=loc==2?0:0x1fffff;}
    Output tick(uint64_t dt=100){
        now+=dt;Tick t;t.records=rs;t.missions=missions;t.completed=completed;t.porter=porter;t.area=area;t.menu=menu;t.account=me;t.now=now;t.world=world;t.loads=loads;t.mules=mules;t.posts=posts;t.lockers=lockers;t.others=others;t.run=job;t.start=start;t.turn=turn;t.crates=crates;t.coming=coming;
        Output o=core.tick(t);
        for(auto& n:o.notices)notices.push_back(n);
        for(auto& n:o.log)logs.push_back(n);
        for(auto& a:o.actions){
            actions.push_back(a);if(!applyActions)continue;
            switch(a.kind){
            case Action::ReplaceMule:{
                // A working replacement adapter removes the old handle and makes the chosen item on the same carrier.
                for(size_t i=0;i<rs.size();++i)if(rs[i].index==a.index&&rs[i].slot==a.slot){
                    auto r=rs[i];rs.erase(rs.begin()+long(i));r.slot=nextSlot++;r.index=nextIndex++;r.hash=a.hash;r.amount=a.amount;rs.push_back(r);break;}
                break;}
            case Action::Create:{auto slot=add(a.hash,a.unit>=0?5:7,1,a.at[0],a.at[1],a.at[2]);story(slot,a);break;}
            case Action::Arrive:{auto slot=add(a.hash,5,1,a.at[0],a.at[1],a.at[2]);story(slot,a);break;}
            case Action::AddToPorter:if(!refuseAdd)add(a.hash,7,2,100,100,20);break;
            case Action::Delete:for(size_t i=0;i<rs.size();++i)if(rs[i].index==a.index){rs.erase(rs.begin()+long(i));break;}break;
            case Action::Move:for(auto& r:rs)if(r.index==a.index)r.position=a.at;break;
            case Action::Tag:for(auto& r:rs)if(r.index==a.index&&r.slot==a.slot)mod::worldcargo::guid(a.id,r.origin);break;
            case Action::Veto:vetoed[a.index]=a.on;break;
            case Action::IntoPost:{if(const auto h=mod::worldpost::holder(a.post);intoPost&&h&&h->type!=mod::worldpost::CarrierMulePost){
                    if(h->type==mod::worldpost::CarrierSam&&fullPlaces.count(h->slot))break;
                    for(auto& r:rs)if(r.index==a.index&&r.slot==a.slot){r.state=(r.state&0xff)|2u<<8;r.carrier=h->type;r.postConstruction=h->construction;r.postSlot=h->slot;}
                    break;}
                uint32_t c=0;uint8_t k=0;if(!intoPost||!mod::worldpost::parse(a.post,c,k))break;
                for(auto& r:rs)if(r.index==a.index&&r.slot==a.slot){r.state=(r.state&0xff)|2u<<8;r.carrier=9;r.carrierId=0x123;r.postConstruction=c;r.postSlot=k;}break;}
            case Action::SetLife:for(auto& r:rs)if(r.index==a.index&&r.slot==a.slot){r.life[0]=a.life[0];r.life[1]=a.life[1];}break;
            case Action::SetAmount:for(auto& r:rs)if(r.index==a.index&&r.slot==a.slot)r.amount=a.amount;break;
            default:break;}}
        return o;}
    void run(unsigned ms,unsigned step=100){for(unsigned t=0;t<ms;t+=step)tick(step);}
    // Ticks until the clock has moved ms, collecting every request.
    std::vector<Request> collect(unsigned ms,unsigned step=100){std::vector<Request> all;for(unsigned t=0;t<ms;t+=step){auto o=tick(step);for(auto& q:o.requests)all.push_back(q);}return all;}
};
static const Request* find(const Output& o,Op op){for(auto& q:o.requests)if(q.op==op)return &q;return nullptr;}
static const Request* find(const std::vector<Request>& v,Op op){for(auto& q:v)if(q.op==op)return &q;return nullptr;}
static bool has(const Output& o,Action::Kind k){for(auto& a:o.actions)if(a.kind==k)return true;return false;}
static const Action* act(const std::vector<Action>& v,Action::Kind k){for(auto& a:v)if(a.kind==k)return &a;return nullptr;}
// A game that has said hello (answered with nothing to settle), with gear records around.
static void boot(Game& g,bool gear=true){
    if(gear){g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,0,1,0,0,0);g.add(4,0,1,0,0,0);}
    auto o=g.tick();const Request* h=find(o,Op::Hello);
    CHECK(h&&g.core.helloPending());
    if(h)g.core.reply(h->tag,200,noAnswers(),g.now);
    g.tick();CHECK(!g.core.helloPending());
}
// The game holds a mirror of the case `id` (ground at x,0,0), made by the core's own action.
static uint64_t ground(Game& g,const std::string& id,double x,uint32_t hash=Crate){
    g.core.feed(200,feedOf({cj(id,"ground","",x,0,0,hash)}),g.now);
    g.tick();   // Create
    g.tick();   // the record appears: claimed as the mirror
    Record* r=g.hashed(hash,1);CHECK(r);return r?r->slot:0;
}

static void answers(){
    auto f=parseFeed(R"({"format":1,"version":"ab-3","full":true,"on":true,"more":true,"wait_ms":100,"cases":[
        {"id":"cA","hash":-1,"item":5,"where":"ground","x":1.5,"y":-2,"z":3,"yaw":0.5,"area":226,"life":[1,0.25],"amount":125.5,"lease":"bob","until":99,"changed":4,"mission":12},
        {"id":"","where":"ground","x":1,"y":2,"z":3},{"id":"cB","where":"","x":1,"y":2,"z":3},{"id":"cC","where":"porter","holder":"amy","x":0,"y":0,"z":0}],
        "removed":["cZ",4,""]})");
    CHECK(f.read&&f.full&&f.more&&f.on&&f.version=="ab-3"&&f.waitMs==500&&f.cases.size()==2&&f.removed==std::vector<std::string>{"cZ"});
    if(f.cases.size()==2){auto& c=f.cases[0];
        CHECK(c.id=="cA"&&c.hash==0xffffffffu&&c.item==5&&c.where=="ground"&&c.at[0]==1.5&&c.at[1]==-2&&c.yaw==0.5&&c.area==226&&c.life[1]==0.25f&&
              c.lease=="bob"&&c.until==99&&c.changed==4&&c.mission==12&&c.amount==125.5f&&f.cases[1].holder=="amy"&&f.cases[1].amount==0);}
    {auto n=parseFeed(R"({"format":1,"version":42,"full":false,"on":true,"more":false,"wait_ms":500,"cases":[],"removed":[]})");CHECK(n.read&&n.version=="42"&&n.waitMs==500);}   // the server's version is a number
    CHECK(!parseFeed("{").read&&!parseFeed(R"({"format":2,"version":"x"})").read&&!parseFeed(R"({"format":1,"version":"x","on":false})").on);
    auto r=parseReply(200,okOf(cj("c1","porter","me",0,0,0)));CHECK(r.ok&&r.hasCase&&r.c.id=="c1"&&r.c.holder=="me");
    r=parseReply(409,movedOf(cj("c1","porter","bob",0,0,0)));CHECK(!r.ok&&r.hasCase&&r.code=="moved"&&r.c.holder=="bob");
    CHECK(!parseReply(403,"{}").hasCase&&!parseReply(200,"{").ok);
    CHECK(!r.existing&&parseReply(200,existingOf(cj("c1","porter","me",0,0,0))).existing);
    auto h=parseHello(200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+cj("c1","porter","me",0,0,0)+R"(},{"i":1,"do":"remove"},{"i":2,"do":"bogus"},{"i":-1,"do":"keep"}]})");
    CHECK(h.ok&&h.answers.size()==2&&h.answers[0].action=="keep"&&h.answers[0].hasCase&&h.answers[1].action=="remove"&&!h.answers[1].hasCase);
    CHECK(!parseHello(500,"{}").ok);
}
static std::string field(const std::string& b,const std::string& k){auto v=json::parse(b).get(k);return v.isString()?v.string():std::to_string(v.integer());}
static void bodies(){
    Request q;q.op=Op::Take;q.id="c1";q.fromWhere="ground";q.fromHolder="";
    CHECK(body(q)==R"({"op":"take","id":"c1","from":{"where":"ground","holder":""}})");
    q.op=Op::Reserve;CHECK(field(body(q),"op")=="reserve");q.op=Op::Release;CHECK(field(body(q),"op")=="release");
    q.op=Op::Deliver;q.fromWhere="porter";q.fromHolder="me";CHECK(body(q)==R"({"op":"deliver","id":"c1","from":{"where":"porter","holder":"me"}})");
    q.op=Op::Gone;CHECK(field(body(q),"op")=="gone");
    q=Request{};q.op=Op::Make;q.ref=9;q.hash=Crate;q.life[0]=1;q.life[1]=0.5f;q.where="ground";q.at={1,2,3};q.yaw=0.5;q.area=226;
    CHECK(body(q)==R"({"op":"make","ref":9,"hash":77,"item":0,"life":[1,0.5],"amount":0,"where":"ground","x":1,"y":2,"z":3,"area":226,"yaw":0.5})");
    q.amount=125.5f;CHECK(json::parse(body(q)).get("amount").real()==125.5);
    q.mission=5;q.item=6;CHECK(field(body(q),"mission")=="5"&&field(body(q),"item")=="6");
    q=Request{};q.op=Op::Put;q.id="c1";q.fromWhere="porter";q.fromHolder="me";q.where="vehicle";q.carrier="y3";q.at={1,2,3};q.area=226;
    auto d=json::parse(body(q));CHECK(d.get("op").string()=="put"&&d.get("where").string()=="vehicle"&&d.get("carrier").string()=="y3"&&d.get("x").real()==1);
    q=Request{};q.op=Op::Lose;q.id="c1";q.fromWhere="porter";q.fromHolder="me";q.at={4,5,6};q.area=7;
    d=json::parse(body(q));CHECK(d.get("op").string()=="lose"&&d.get("z").real()==6&&d.get("area").integer()==7);
    q=Request{};q.op=Op::Give;q.id="c1";q.fromWhere="porter";q.fromHolder="me";q.to="bob";
    d=json::parse(body(q));CHECK(d.get("to").string()=="bob"&&d.get("dest").string()=="porter");
    q.dest="vehicle";CHECK(field(body(q),"dest")=="vehicle");
    q=Request{};q.op=Op::Life;LifeOf l;l.id="c1";l.life[0]=0.5f;l.life[1]=0.25f;q.lives.push_back(l);
    CHECK(body(q)==R"({"op":"life","cases":[{"id":"c1","life":[0.5,0.25],"amount":0}]})");
    q=Request{};q.op=Op::Hello;Held h;h.hash=Crate;h.life[0]=1;h.life[1]=0;q.held.push_back(h);
    CHECK(body(q)==R"({"op":"hello","held":[{"hash":77,"life":[1,0]}],"job":0})");q.job=7;CHECK(field(body(q),"job")=="7");
}

// ---- the convergence table, row by row -----------------------------------------------------------------------------
static void rowGroundNothing(){
    Game g("me");boot(g);
    g.core.feed(200,feedOf({cj("c1","ground","",5,0,0)}),g.now);
    auto o=g.tick();const Action* a=act(o.actions,Action::Create)?&o.actions[0]:nullptr;
    CHECK(a&&a->kind==Action::Create&&a->hash==Crate&&a->at[0]==5&&a->id=="c1"&&a->life[1]==0.5f&&o.requests.empty());
    // The record that appears is the one made for the ledger: mapped as a mirror, never reported back.
    auto reqs=g.collect(3000);
    CHECK(reqs.empty()&&g.count(Crate)==1);
    Record* r=g.hashed(Crate);CHECK(r&&g.core.caseOf(r->slot)=="c1"&&g.core.mirror(r->slot)&&g.core.mapped()==1);
    CHECK(g.actions.size()==1);   // made once
    // A case in another area, or beyond the make range, is not made.
    Game h("me");boot(h);
    h.core.feed(200,feedOf({cj("far","ground","",5000,0,0),cj("area","ground","",5,0,0)}),h.now);
    h.area=999;h.tick();CHECK(h.actions.empty());
    // Ten cases at once: at most makesPerTick, nearest first.
    Game m("me");boot(m);std::vector<std::string> cs;for(int i=0;i<10;++i)cs.push_back(cj("k"+std::to_string(i),"ground","",double(50+i),0,0,Crate+i));
    m.core.feed(200,feedOf(cs),m.now);o=m.tick();CHECK(o.actions.size()==8&&o.actions[0].id=="k0"&&o.actions[7].id=="k7");
    m.tick();m.tick();o=m.tick();CHECK(m.count(Crate)==1&&m.core.mapped()==10&&!m.core.helloPending());   // ten made records are not a load
}
static void rowGroundElsewhere(){
    Game g("me");boot(g);uint64_t s=ground(g,"c1",5);
    g.run(1500);
    g.core.feed(200,feedOf({cj("c1","ground","",20,0,0,Crate,"",2)}),g.now);
    auto o=g.tick();const Action* m=act(o.actions,Action::Move);
    CHECK(m&&m->at[0]==20&&m->index==g.rec(s)->index);
    o=g.tick();CHECK(!has(o,Action::Move));   // once; the record is where the ledger says now
    // Less than a metre off: left alone.
    Game h("me");boot(h);ground(h,"c1",5);h.run(1500);
    h.core.feed(200,feedOf({cj("c1","ground","",5.6,0,0,Crate,"",2)}),h.now);CHECK(!has(h.tick(),Action::Move));
}
static void rowPorterNothing(){
    Game g("me");boot(g);
    g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);
    auto o=g.tick();CHECK(has(o,Action::AddToPorter)&&o.actions[0].hash==Crate&&o.actions[0].id=="c1"&&o.requests.empty());
    auto reqs=g.collect(2000);
    Record* r=g.hashed(Crate,2);CHECK(r&&reqs.empty()&&g.core.caseOf(r->slot)=="c1"&&g.core.mirror(r->slot)&&g.count(Crate)==1);
    CHECK(g.actions.size()==1);
    // The game cannot add it (full load): made at his feet, put there in the ledger.
    Game h("me");boot(h);h.refuseAdd=true;h.porter={4,5,6};
    h.core.feed(200,feedOf({cj("c2","porter","me",0,0,0)}),h.now);h.tick();
    h.core.addFailed("c2",h.now);o=h.tick();
    const Request* p=find(o,Op::Put);const Action* c=act(o.actions,Action::Create);
    CHECK(p&&p->id=="c2"&&p->where=="ground"&&p->at[0]==4&&p->fromWhere=="porter"&&p->fromHolder=="me");
    CHECK(c&&c->atFeet&&c->at[0]==4&&c->at[2]==6&&c->hash==Crate);
    h.core.reply(p->tag,200,okOf(cj("c2","ground","",4,5,6,Crate,"",2)),h.now);
    auto reqs2=h.collect(3000);CHECK(!find(reqs2,Op::Make)&&h.count(Crate)==1);
    Record* mine=h.hashed(Crate,1);CHECK(mine&&h.core.caseOf(mine->slot)=="c2");
}
static void rowOthers(){
    struct Row{const char* where;const char* holder;bool carried;};
    // A case the ledger gives to someone else, delivered, gone or lost: this game's copy goes, in the world or carried.
    for(Row row:{Row{"porter","bob",false},Row{"porter","bob",true},Row{"delivered","",false},Row{"gone","",false},Row{"lost","",true},Row{"vehicle","bob",false},Row{"cart","bob",false},Row{"shelf","bob",false},Row{"shelf","bob",true}}){
        Game g("me");boot(g);uint64_t s;
        if(row.carried){g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();s=g.hashed(Crate,2)?g.hashed(Crate,2)->slot:0;}
        else s=ground(g,"c1",5);
        CHECK(s&&g.core.caseOf(s)=="c1");
        uint32_t index=g.rec(s)->index;
        g.core.feed(200,feedOf({cj("c1",row.where,row.holder,5,0,0,Crate,"",2)}),g.now);
        auto o=g.tick();const Action* d=act(o.actions,Action::Delete);
        if(!(d&&d->index==index&&g.count(Crate)==0)){std::fprintf(stderr,"row %s carried=%d\n",row.where,row.carried);}
        CHECK(d&&d->index==index&&g.count(Crate)==0&&g.core.caseOf(s).empty());
        CHECK(g.collect(2000).empty());}
    // My own vehicle and a locker are not this loop's business: the record stays.
    Game g("me");boot(g);uint64_t s=ground(g,"c1",5);
    g.core.feed(200,feedOf({cj("c1","vehicle","me",5,0,0,Crate,"",2)}),g.now);g.tick();CHECK(g.count(Crate)==1&&g.core.caseOf(s)=="c1");
    g.core.feed(200,feedOf({cj("c1","locker","",5,0,0,Crate,"",3)}),g.now);g.tick();CHECK(g.count(Crate)==1);
}
static void rowSetDown(){
    // A shared-kind record set down by this porter: carried, then lying; `make` on the ground once it has settled.
    Game g("me");g.add(Crate,7,2,100,100,20);g.porter={0,0,0};boot(g,false);
    uint64_t s=g.rs[0].slot;
    g.set(s,1,100,100,20);g.run(2000);   // put down, still at its carry-frame place
    CHECK(g.collect(4000).empty());
    g.set(s,1,3,0,0);                    // the game wrote the real place
    auto reqs=g.collect(600);CHECK(reqs.empty());
    reqs=g.collect(1000);const Request* m=find(reqs,Op::Make);
    CHECK(m&&reqs.size()==1&&m->where=="ground"&&m->hash==Crate&&m->at[0]==3&&m->ref&&m->area==226&&m->life[1]==0.5f);
    CHECK(g.collect(3000).empty());      // told once
    g.core.reply(m->tag,200,okOf(cj("c9","ground","me",3,0,0)),g.now);
    CHECK(g.core.caseOf(s)=="c9"&&!g.core.mirror(s)&&!find(g.collect(3000),Op::Make));
    // Picked up again: the ledger is told by `take`.
    g.set(s,2,100,100,20);g.rec(s)->carrier=0;auto o=g.tick();const Request* t=find(o,Op::Take);
    CHECK(t&&t->id=="c9"&&t->fromWhere=="ground");
    // A refused make is never retried; a transient failure is, with the same ref.
    Game h("me");h.add(Crate,7,2,100,100,20);boot(h,false);uint64_t hs=h.rs[0].slot;h.set(hs,1,3,0,0);
    reqs=h.collect(1500);m=find(reqs,Op::Make);CHECK(m);
    uint64_t ref=m->ref;h.core.reply(m->tag,0,"",h.now);
    CHECK(h.collect(2000).empty());reqs=h.collect(2000);m=find(reqs,Op::Make);CHECK(m&&m->ref==ref);
    h.core.reply(m->tag,429,"{}",h.now);CHECK(h.collect(8000).empty());
    // Not shared: a body (kind 5, story cargo), a cart (kind 4: its record makes a carrier), a case of an order.
    Game k("me");k.add(5,mod::cargo::KindCart,2,100,100,20);k.add(6,mod::cargo::KindBody,2,100,100,20);k.add(7,7,2,100,100,20);k.rs[2].mission=44;boot(k,false);
    for(auto& r:k.rs)k.set(r.slot,1,2,0,0);
    CHECK(k.collect(5000).empty());
    // Every other kind he sets down is shared, not only raw materials (7): an ordinary case (0), a weapon, PCC or ladder
    // (1, 2), an item (3), equipment (6) (live census 2026-12-07: only raw materials carry 7).
    for(uint8_t kind:{uint8_t(0),uint8_t(1),uint8_t(2),uint8_t(3),uint8_t(6)}){
        Game e("me");e.add(Crate,kind,2,100,100,20);boot(e,false);e.set(e.rs[0].slot,1,3,0,0);
        auto made=e.collect(2000);const Request* em=find(made,Op::Make);
        CHECK(em&&made.size()==1&&em->hash==Crate&&em->at[0]==3);
        if(!em)std::fprintf(stderr,"kind %u set down: no make\n",unsigned(kind));}
    // A record that appears near him (set down from the cargo menu): fresh and near; one that appears far away is not his.
    Game n("me");boot(n);n.add(Crate,7,1,5,0,0);n.add(Other,7,1,60,0,0);
    reqs=n.collect(2000);CHECK(reqs.size()==1&&reqs[0].op==Op::Make&&reqs[0].hash==Crate);
    // World cargo the game puts near him (a map item's GUID, a generator's record) is not his set-down, whatever its kind and
    // with share_world_cargo off too: each game keeps its own; the same record without them is made.
    for(int which=0;which<3;++which){
        Config off;off.worldCargo=false;Game wc("me",off);boot(wc);auto slot=wc.add(Crate,0,1,5,0,0);
        if(which==1)wc.rec(slot)->origin=mod::worldcargo::Guid{{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16}};
        if(which==2){wc.rec(slot)->generator=77;wc.rec(slot)->round=3;}
        auto got=wc.collect(3000);CHECK(which==0?find(got,Op::Make)!=nullptr:got.empty());
        if(which){wc.set(slot,2,0,0,0);wc.collect(500);wc.set(slot,1,9,0,0);CHECK(wc.collect(3000).empty());}}   // carried and set down: still the game's own
    // The cargo menu open: nothing is made until it closes.
    Game o2("me");boot(o2);o2.add(Crate,7,1,5,0,0);o2.menu=Menu::Open;CHECK(o2.collect(3000).empty());
    o2.menu=Menu::Closed;CHECK(find(o2.collect(300),Op::Make));
    // What was there when the game was first looked at is not his set-down.
    Game p("me");p.add(Crate,7,1,5,0,0);boot(p);CHECK(p.collect(4000).empty());
}
static void vanishing(){
    // A ground case whose record vanishes near the porter: `gone`. Far away it is only unloaded: made again later.
    Game g("me");boot(g);uint64_t s=ground(g,"c1",5);
    g.rs.erase(g.rs.begin()+long(g.rs.size()-1));(void)s;
    auto o=g.tick();const Request* r=find(o,Op::Gone);CHECK(r&&r->id=="c1"&&r->fromWhere=="ground");
    Game f("me");boot(f);ground(f,"c1",5);f.porter={200,0,0};f.rs.pop_back();
    CHECK(f.collect(500).empty());   // nothing told
    f.porter={0,0,0};f.run(11000);CHECK(f.count(Crate)==1&&f.core.mapped()==1);   // shown again
    // A carried case that vanishes: `gone` (used up), never lost cargo for the others; `lose` at his place when the
    // wrapper saw the game make it lost cargo; `deliver` when it saw the delivery.
    Game u("me");boot(u);u.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),u.now);u.tick();u.tick();u.rs.pop_back();
    o=u.tick();CHECK(find(o,Op::Gone)&&!find(o,Op::Lose));
    Game h("me");boot(h);h.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),h.now);h.tick();h.tick();
    uint64_t hs=h.hashed(Crate,2)->slot;h.core.lost(hs);h.porter={7,8,9};h.rs.pop_back();
    o=h.tick();r=find(o,Op::Lose);CHECK(r&&r->id=="c1"&&r->fromWhere=="porter"&&r->fromHolder=="me"&&r->at[0]==7&&r->at[2]==9);
    Game d("me");boot(d);d.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),d.now);d.tick();d.tick();
    d.core.delivered(d.hashed(Crate,2)->slot);d.rs.pop_back();(void)hs;
    o=d.tick();CHECK(find(o,Op::Deliver)&&!find(o,Op::Lose));
    // One he put down meanwhile: `put` and the record stays.
}
static void carriedPutDown(){
    Game g("me");boot(g);g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();
    uint64_t s=g.hashed(Crate,2)->slot;
    g.set(s,1,100,100,20);CHECK(g.collect(6000).empty());   // carry frame
    g.set(s,1,2,3,0);auto reqs=g.collect(1500);const Request* p=find(reqs,Op::Put);
    CHECK(p&&p->id=="c1"&&p->where=="ground"&&p->at[0]==2&&p->at[1]==3&&p->fromWhere=="porter"&&p->fromHolder=="me");
    g.core.reply(p->tag,200,okOf(cj("c1","ground","",2,3,0,Crate,"",2)),g.now);
    CHECK(!find(g.collect(2000),Op::Put)&&g.core.caseOf(s)=="c1");
    // With the menu open the put-down waits for it to close.
    Game h("me");boot(h);h.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),h.now);h.tick();h.tick();
    uint64_t hs=h.hashed(Crate,2)->slot;h.menu=Menu::Open;h.set(hs,1,2,3,0);CHECK(h.collect(3000).empty());
    h.menu=Menu::Closed;CHECK(find(h.collect(300),Op::Put));
}

// ---- reserve, veto, pick-up -------------------------------------------------------------------------------------------
static void reserving(){
    Config near;near.reserveNear=true;
    Game g("me",near);boot(g);g.porter={0,0,0};uint64_t s=ground(g,"c1",8);(void)s;
    CHECK(g.collect(3000).empty());          // 8 m: not near
    g.porter={5,0,0};CHECK(g.collect(1000).empty());   // 3 m: near, but not within reach (a Sam beside it keeps nothing)
    g.porter={6.5,0,0};                      // 1.5 m: within reach
    auto o=g.tick();const Request* r=find(o,Op::Reserve);
    CHECK(r&&r->id=="c1"&&r->fromWhere=="ground"&&r->fromHolder.empty());
    g.core.reply(r->tag,200,okOf(cj("c1","ground","",8,0,0,Crate,"me",2,50)),g.now);
    CHECK(g.collect(3500).empty());          // leased: renewed after 4 s, not before
    auto reqs=g.collect(1000);CHECK(find(reqs,Op::Reserve));
    // Leaving releases (not at the first step beyond 2 m: 3 m is the limit).
    g.porter={5.5,0,0};reqs=g.collect(300);CHECK(!find(reqs,Op::Release));
    g.porter={-5,0,0};reqs=g.collect(300);CHECK(find(reqs,Op::Release)&&find(reqs,Op::Release)->id=="c1");
    CHECK(g.collect(2000).empty());
    // Another porter's lease: no reserve, and this copy is vetoed until the lease is gone.
    Game h("me",near);boot(h);uint64_t hs=ground(h,"c1",8);h.porter={40,0,0};
    h.core.feed(200,feedOf({cj("c1","ground","",8,0,0,Crate,"bob",2,50)}),h.now);
    uint32_t index=h.rec(hs)->index;
    o=h.tick();CHECK(!h.vetoed.count(index)||!h.vetoed[index]);   // 32 m away: not vetoed (the bit is the game's removal mark)
    h.porter={6.5,0,0};
    o=h.tick();CHECK(!find(o,Op::Reserve));
    CHECK(h.vetoed.count(index)&&h.vetoed[index]);
    reqs=h.collect(5000);CHECK(!find(reqs,Op::Reserve)&&h.vetoed[index]);
    // The lease lapses (no refresh for 11 s): the veto is lifted and he may reserve.
    reqs=h.collect(7000);CHECK(!h.vetoed[index]&&find(reqs,Op::Reserve));
    // The case in another area is not reserved.
    Game a("me",near);boot(a);ground(a,"c1",8);a.porter={6.5,0,0};a.area=5;CHECK(a.collect(1000).empty());
    // By default nothing is reserved on approach: a Sam standing beside a crate keeps nothing (live wulw9d); the take is
    // the claim.
    {Game t("me");boot(t);ground(t,"c1",8);t.porter={7.2,0,0};CHECK(t.collect(10000).empty());}
    // A reserve the server refuses (another's lease) vetoes his copy at the next tick (the game's pick-up skips it).
    {Config near;near.reserveNear=true;Game v("me",near);boot(v);uint64_t one=ground(v,"c1",8);v.porter={7,0,0};const uint32_t idx=v.rec(one)->index;
     auto o=v.tick();const Request* r=find(o,Op::Reserve);CHECK(r);
     if(r)v.core.reply(r->tag,409,okOf(cj("c1","ground","",8,0,0,Crate,"bob",2,50)),v.now);
     v.tick();CHECK(v.vetoed.count(idx)&&v.vetoed[idx]);}
}
static void pickup(){
    // Menu known closed: reported in the very tick the record turns location 2, without a step.
    Game g("me");boot(g);uint64_t s=ground(g,"c1",3);g.collect(300);
    g.set(s,2,100,100,20);g.rec(s)->carrier=0;auto o=g.tick();const Request* t=find(o,Op::Take);
    CHECK(t&&t->id=="c1"&&t->fromWhere=="ground"&&t->fromHolder.empty()&&field(body(*t),"op")=="take");
    g.core.reply(t->tag,200,okOf(cj("c1","porter","me",3,0,0,Crate,"",2)),g.now);
    CHECK(g.collect(2000).empty()&&g.hashed(Crate,2)&&g.core.caseOf(s)=="c1");
    // The menu stages items (location 2) and puts back what is left: nothing while open, even when he walks.
    Game h("me");boot(h);uint64_t hs=ground(h,"c1",3);h.collect(300);
    h.menu=Menu::Open;h.set(hs,2,100,100,20);
    for(int i=0;i<10;++i){h.porter[0]+=0.3;CHECK(!find(h.tick(),Op::Take));}
    h.menu=Menu::Closed;o=h.tick();CHECK(find(o,Op::Take));   // closed with the case still carried
    // Put back before the menu closed: never reported.
    Game k("me");boot(k);uint64_t ks=ground(k,"c1",3);k.collect(300);
    k.menu=Menu::Open;k.set(ks,2,100,100,20);k.run(500);k.set(ks,1,3,0,0);k.run(300);
    k.menu=Menu::Closed;CHECK(k.collect(3000).empty());
    // Unknown menu: the 0.5 m walk is the fallback.
    Game u("me");boot(u);uint64_t us=ground(u,"c1",3);u.collect(300);
    u.menu=Menu::Unknown;u.set(us,2,100,100,20);u.rec(us)->carrier=0;CHECK(!find(u.tick(),Op::Take));
    u.porter[0]+=0.3;CHECK(!find(u.tick(),Op::Take));
    u.porter[0]+=0.3;CHECK(find(u.tick(),Op::Take));
    // Unknown and standing still: never reported (what the menu staged and gave back).
    Game w("me");boot(w);uint64_t ws=ground(w,"c1",3);w.collect(300);w.menu=Menu::Unknown;w.set(ws,2,100,100,20);w.rec(ws)->carrier=0;CHECK(w.collect(5000).empty());
    // Unknown menu, the carrier known: on the Player (E, a grab) reported at once; staged by the menu (Ground) not, even
    // after a walk, until the menu puts it on the Player.
    Game e("me");boot(e);uint64_t es=ground(e,"c1",3);e.collect(300);e.menu=Menu::Unknown;
    e.set(es,2,100,100,20);e.rec(es)->carrier=mod::cargo::CarrierPlayer;CHECK(find(e.tick(),Op::Take));
    Game m("me");boot(m);uint64_t ms=ground(m,"c1",3);m.collect(300);m.menu=Menu::Unknown;
    m.set(ms,2,100,100,20);m.rec(ms)->carrier=mod::cargo::CarrierGround;
    for(int i=0;i<5;++i){m.porter[0]+=0.3;CHECK(!find(m.tick(),Op::Take));}
    m.rec(ms)->carrier=mod::cargo::CarrierPlayer;CHECK(find(m.tick(),Op::Take));
}
// Set down through the cargo menu: the record sits on the menu's Ground carrier until the menu closes, then on the ground.
static void menuDrop(){
    const auto stage=[](Game& g,uint64_t s){g.set(s,2,100,100,20);g.rec(s)->carrier=mod::cargo::CarrierGround;};
    const auto seen=[](const std::vector<Request>& v){return find(v,Op::Put)||find(v,Op::Make)||find(v,Op::Take);};
    // A case of the ledger he carries: said while the menu is still open, at his place; then where it lies.
    Game g("me");boot(g);g.porter={50,60,7};g.menu=Menu::Unknown;g.core.feed(200,feedOf({cj("c1","porter","me",50,60,7)}),g.now);g.tick();g.tick();
    uint64_t s=g.hashed(Crate,2)->slot;stage(g,s);CHECK(g.collect(300).empty());
    auto reqs=g.collect(700);const Request* p=find(reqs,Op::Put);
    CHECK(p&&p->id=="c1"&&p->where=="ground"&&p->at[0]==50&&p->at[1]==60&&p->fromWhere=="porter");if(!p)return;
    g.core.reply(p->tag,200,okOf(cj("c1","ground","",50,60,7,Crate,"",2)),g.now);
    CHECK(!seen(g.collect(20000)));                       // the menu stays open: told once, not taken
    g.actions.clear();g.set(s,1,100,100,20);CHECK(!seen(g.collect(2000))&&!act(g.actions,Action::Move));   // released, still at its carry-frame place
    g.set(s,1,50.8,60,7);reqs=g.collect(1500);p=find(reqs,Op::Put);
    CHECK(p&&p->fromWhere=="ground"&&p->at[0]==50.8&&!act(g.actions,Action::Move));if(!p)return;
    g.core.reply(p->tag,200,okOf(cj("c1","ground","",50.8,60,7,Crate,"",3)),g.now);
    CHECK(!seen(g.collect(5000))&&!act(g.actions,Action::Move)&&g.count(Crate)==1);
    // Put back onto his back in the menu: a take. Taken by another while his menu has it: his copy goes.
    for(bool bob:{false,true}){
        Game h("me");boot(h);h.porter={50,60,7};h.menu=Menu::Unknown;h.core.feed(200,feedOf({cj("c1","porter","me",50,60,7)}),h.now);h.tick();h.tick();
        uint64_t hs=h.hashed(Crate,2)->slot;stage(h,hs);reqs=h.collect(1000);p=find(reqs,Op::Put);CHECK(p);if(!p)return;
        h.core.reply(p->tag,200,okOf(cj("c1","ground","",50,60,7,Crate,"",2)),h.now);
        if(bob){h.core.feed(200,feedOf({cj("c1","porter","bob",50,60,7,Crate,"",3)}),h.now);h.run(300);CHECK(h.count(Crate)==0);}
        else{h.rec(hs)->carrier=mod::cargo::CarrierPlayer;CHECK(find(h.collect(300),Op::Take));}}
    // His own item, not a case yet: made at once too, and placed again where it lies.
    Game o("me");o.add(Crate,7,2,100,100,20);o.porter={50,60,7};o.menu=Menu::Unknown;boot(o,false);uint64_t os=o.rs[0].slot;
    stage(o,os);reqs=o.collect(1000);const Request* m=find(reqs,Op::Make);CHECK(m&&m->where=="ground"&&m->at[0]==50);if(!m)return;
    o.core.reply(m->tag,200,okOf(cj("c9","ground","",50,60,7)),o.now);CHECK(!seen(o.collect(3000))&&o.core.caseOf(os)=="c9");
    o.set(os,1,49.2,60,7);reqs=o.collect(1500);p=find(reqs,Op::Put);CHECK(p&&p->id=="c9"&&p->at[0]==49.2);
    // What the menu takes up from the ground never left his back: nothing is said, for a loose item or for a case.
    Game w("me");boot(w);w.porter={50,60,7};w.menu=Menu::Unknown;uint64_t loose=w.add(Crate,7,1,51,60,7);w.run(40000);
    stage(w,loose);CHECK(!seen(w.collect(5000)));
}
// The game's event flag is up with the cargo menu: only menuTick runs, then tick() again when it closes.
static void menuEvent(){
    const auto stage=[](Game& g,uint64_t s){g.set(s,2,100,100,20);g.rec(s)->carrier=mod::cargo::CarrierGround;};
    const auto menu=[](Game& g,unsigned ms){std::vector<Request> all;for(unsigned t=0;t<ms;t+=250){g.now+=250;auto o=g.core.menuTick(g.rs,g.now);CHECK(o.actions.empty());for(auto& q:o.requests)all.push_back(q);}return all;};
    {Game early("me");early.add(Crate,7,2,0,0,0);CHECK(menu(early,2000).empty());}   // before the hello: nothing
    for(int end=0;end<3;++end){   // 0 confirmed, 1 undone, 2 taken by another meanwhile
        Game g("me");const uint64_t loose=g.add(Crate,7,1,51,60,7);boot(g);   // lay there from the start: never a case
        g.porter={50,60,7};g.menu=Menu::Unknown;g.core.feed(200,feedOf({cj("c1","porter","me",50,60,7)}),g.now);g.tick();g.tick();
        const uint64_t s=g.hashed(Crate,2)->slot;
        CHECK(menu(g,2000).empty());stage(g,loose);CHECK(menu(g,3000).empty());   // the menu took up what lay there: not said
        stage(g,s);CHECK(menu(g,500).empty());auto reqs=menu(g,500);
        CHECK(reqs.size()==1&&reqs[0].op==Op::Put&&reqs[0].id=="c1"&&reqs[0].where=="ground"&&reqs[0].at[0]==50);if(reqs.size()!=1)return;
        g.core.reply(reqs[0].tag,200,okOf(cj("c1","ground","",50,60,7,Crate,"",2)),g.now);CHECK(menu(g,20000).empty());
        g.set(loose,1,51,60,7);g.actions.clear();
        if(end==0){g.set(s,1,100,100,20);CHECK(g.collect(1500).empty());g.set(s,1,50.8,60,7);reqs=g.collect(1500);const Request* p=find(reqs,Op::Put);
            CHECK(p&&p->at[0]==50.8&&g.actions.empty()&&!find(reqs,Op::Make));}
        else if(end==1){g.set(s,2,50,60,7);reqs=menu(g,1000);CHECK(reqs.empty());CHECK(find(g.collect(300),Op::Take));}
        else{g.core.feed(200,feedOf({cj("c1","porter","bob",50,60,7,Crate,"",3)}),g.now);CHECK(menu(g,1000).empty()&&g.rec(s));g.set(s,1,50.8,60,7);g.run(300);CHECK(!g.rec(s)&&g.rec(loose));}}
    Game o("me");o.add(Crate,7,2,0,0,0);o.porter={50,60,7};boot(o,false);stage(o,o.rs[0].slot);   // his own item: made
    auto reqs=menu(o,1000);CHECK(reqs.size()==1&&reqs[0].op==Op::Make&&reqs[0].at[0]==50);
}
static void loser(){
    Game g("me");boot(g);uint64_t s=ground(g,"c1",3);g.collect(300);
    g.set(s,2,100,100,20);g.rec(s)->carrier=0;auto o=g.tick();const Request* t=find(o,Op::Take);CHECK(t);
    uint32_t index=g.rec(s)->index;
    g.core.reply(t->tag,409,movedOf(cj("c1","porter","bob",3,0,0,Crate,"",5)),g.now);
    o=g.tick();const Action* d=act(o.actions,Action::Delete);
    CHECK(d&&d->index==index&&g.count(Crate)==0&&g.notices==std::vector<std::string>{"bob already has it"});
    CHECK(g.core.caseOf(s).empty()&&g.collect(3000).empty()&&g.count(Crate)==0);   // not made again: it is bob's
    // The server gave no name: the porter is never shown an account id.
    Game anon("me");boot(anon);uint64_t as=ground(anon,"c1",3);anon.collect(300);anon.set(as,2,100,100,20);o=anon.tick();t=find(o,Op::Take);CHECK(t);
    anon.core.reply(t->tag,409,R"({"format":1,"code":"moved","case":{"id":"c1","hash":)"+std::to_string(int64_t(Crate))+R"(,"where":"porter","holder":"zygo_1a2b","x":3,"y":0,"z":0,"area":226,"changed":5,"life":[1,0.5]}})",anon.now);
    anon.tick();CHECK(anon.notices==std::vector<std::string>{"Another player already has it"});
    // The real state is `ground` again (he put it back): the copy goes and the case is shown again where it lies.
    Game h("me");boot(h);uint64_t hs=ground(h,"c1",3);h.collect(300);
    h.set(hs,2,100,100,20);o=h.tick();t=find(o,Op::Take);CHECK(t);
    h.core.reply(t->tag,409,movedOf(cj("c1","ground","",9,0,0,Crate,"",5)),h.now);
    h.tick();CHECK(h.notices.empty());h.run(200);CHECK(h.count(Crate)==1&&h.hashed(Crate,1)&&h.hashed(Crate,1)->position[0]==9);
    // No such case any more (404): the copy goes and the case is forgotten.
    Game n("me");boot(n);uint64_t ns=ground(n,"c1",3);n.collect(300);
    n.set(ns,2,100,100,20);o=n.tick();t=find(o,Op::Take);CHECK(t);n.core.reply(t->tag,404,"{}",n.now);
    n.tick();CHECK(n.count(Crate)==0&&!n.core.find("c1"));
}

// A small ledger, for two porters racing for one case.
struct Ledger {
    struct C{std::string where="ground",holder,lease;double x=0;int64_t changed=1;};
    std::map<std::string,C> cases;
    std::string show(const std::string& id){auto& c=cases[id];return cj(id,c.where,c.holder,c.x,0,0,Crate,c.lease,c.changed);}
    // answers a request from `who`: {status, body}
    std::pair<int,std::string> post(const Request& q,const std::string& who){
        auto it=cases.find(q.id);if(it==cases.end())return {404,"{}"};C& c=it->second;
        if(q.op==Op::Take){
            if(c.where!=q.fromWhere||c.holder!=q.fromHolder||(!c.lease.empty()&&c.lease!=who))return {409,movedOf(show(q.id))};
            c.where="porter";c.holder=who;c.lease.clear();++c.changed;return {200,okOf(show(q.id))};}
        if(q.op==Op::Reserve){
            if(c.where!="ground"||(!c.lease.empty()&&c.lease!=who))return {409,movedOf(show(q.id))};
            c.lease=who;++c.changed;return {200,okOf(show(q.id))};}
        return {200,okOf(show(q.id))};}
};
static void race(){
    Ledger L;L.cases["c1"].x=2;
    Game a("alice"),b("bob");boot(a);boot(b);
    for(Game* g:{&a,&b})g->core.feed(200,feedOf({L.show("c1")}),g->now);
    a.tick();b.tick();a.tick();b.tick();
    Record* ra=a.hashed(Crate,1);Record* rb=b.hashed(Crate,1);CHECK(ra&&rb);
    uint64_t sa=ra->slot,sb=rb->slot;
    // Both press the button in the same 100 ms: both games let them (no reserve answers reached either game).
    a.set(sa,2,100,100,20);b.set(sb,2,100,100,20);
    auto oa=a.tick();auto ob=b.tick();const Request* ta=find(oa,Op::Take);const Request* tb=find(ob,Op::Take);
    CHECK(ta&&tb);
    auto ans=L.post(*ta,"alice");a.core.reply(ta->tag,ans.first,ans.second,a.now);CHECK(ans.first==200);
    ans=L.post(*tb,"bob");b.core.reply(tb->tag,ans.first,ans.second,b.now);CHECK(ans.first==409);
    a.tick();b.tick();
    CHECK(a.hashed(Crate,2)&&a.core.caseOf(sa)=="c1");           // the winner keeps his
    CHECK(b.count(Crate)==0&&b.core.caseOf(sb).empty());          // the loser's copy is removed
    CHECK(b.notices==std::vector<std::string>{"alice already has it"}&&a.notices.empty());
    // The feed that follows changes nothing: no copy is made again for the loser, nothing is sent by either.
    for(Game* g:{&a,&b})g->core.feed(200,feedOf({L.show("c1")}),g->now);
    CHECK(a.collect(3000).empty()&&b.collect(3000).empty()&&b.count(Crate)==0&&a.count(Crate)==1);
    // With the lease known first, the loser's copy is vetoed before he can press: only one take is ever sent.
    // (Only with reservation on approach, Config::reserveNear; by default the take above is the claim.)
    Config near;near.reserveNear=true;Ledger M;M.cases["c1"].x=2;Game c("alice",near),d("bob",near);boot(c);boot(d);c.porter={1,0,0};d.porter={1,0,0};
    for(Game* g:{&c,&d})g->core.feed(200,feedOf({M.show("c1")}),g->now);
    c.tick();d.tick();
    auto oc=c.tick();auto od=d.tick();const Request* rc=find(oc,Op::Reserve);const Request* rd=find(od,Op::Reserve);CHECK(rc&&rd);
    ans=M.post(*rc,"alice");c.core.reply(rc->tag,ans.first,ans.second,c.now);
    ans=M.post(*rd,"bob");d.core.reply(rd->tag,ans.first,ans.second,d.now);CHECK(ans.first==409);
    d.tick();Record* vd=d.hashed(Crate,1);CHECK(vd&&d.vetoed[vd->index]);
    CHECK(!c.vetoed.count(c.hashed(Crate,1)->index)||!c.vetoed[c.hashed(Crate,1)->index]);
}

// ---- load and hello -----------------------------------------------------------------------------------------------------
static void startAndLoad(){
    // After the start: hello with what the porter carries, and nothing else until it is answered.
    Game g("me");g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,mod::cargo::KindBody,2,0,0,0);g.add(Crate,7,2,100,100,20);g.add(Other,7,2,100,100,20);
    g.core.feed(200,feedOf({cj("c5","ground","",30,0,0,9)}),g.now);
    auto o=g.tick();const Request* h=find(o,Op::Hello);
    CHECK(h&&o.requests.size()==1&&o.actions.empty()&&h->held.size()==2&&h->held[0].hash==Crate&&h->held[1].hash==Other&&h->held[0].life[1]==0.5f);
    CHECK(field(body(*h),"op")=="hello"&&json::parse(body(*h)).get("held").items().size()==2);
    g.add(Crate,7,1,5,0,0);   // would be a set-down
    CHECK(g.collect(3000).empty()&&g.actions.empty()&&g.core.helloPending());   // no resend either
    // The answer: keep one, the ledger gave the other away.
    std::string ans=R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+cj("cK","porter","me",0,0,0)+R"(},{"i":1,"do":"remove","case":)"+cj("cB","porter","bob",0,0,0,Other)+"}]}";
    uint32_t bIndex=g.hashed(Other)->index;uint64_t kSlot=g.hashed(Crate,2)->slot;
    g.core.reply(h->tag,200,ans,g.now);CHECK(!g.core.helloPending());
    o=g.tick();const Action* d=act(o.actions,Action::Delete);
    CHECK(d&&d->index==bIndex&&g.count(Other)==0&&g.notices==std::vector<std::string>{"bob already has it"});
    CHECK(g.core.caseOf(kSlot)=="cK"&&!g.core.mirror(kSlot));
    CHECK(act(g.actions,Action::Create)&&act(g.actions,Action::Create)->id=="c5");   // the feed's case is made once it is answered
    // adopt: a case the ledger did not know is his own, now with an id.
    Game a("me");a.add(1,0,1,0,0,0);a.add(Crate,7,2,100,100,20);
    o=a.tick();h=find(o,Op::Hello);a.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"adopt","case":)"+cj("cN","porter","me",0,0,0)+"}]}",a.now);
    a.tick();CHECK(a.core.caseOf(a.hashed(Crate)->slot)=="cN"&&a.collect(2000).empty());
    // The set-down while the hello was unanswered is reported once it is.
    Game s("me");s.add(1,0,1,0,0,0);o=s.tick();h=find(o,Op::Hello);s.add(Crate,7,1,5,0,0);CHECK(s.collect(3000).empty());
    s.core.reply(h->tag,200,noAnswers(),s.now);CHECK(find(s.collect(500),Op::Make));
    // A failed hello is sent again after a pause; a refusal ends the wait.
    Game f("me");f.add(1,0,1,0,0,0);o=f.tick();h=find(o,Op::Hello);f.core.reply(h->tag,0,"",f.now);
    CHECK(f.collect(2000).empty());auto reqs=f.collect(1500);CHECK(find(reqs,Op::Hello)&&f.core.helloPending());
    Game r("me");r.add(1,0,1,0,0,0);o=r.tick();h=find(o,Op::Hello);r.core.reply(h->tag,403,"{}",r.now);CHECK(!r.core.helloPending());
}
static void loading(){
    Game g("me");for(int i=0;i<8;++i)g.add(10+i,0,1,0,0,0);boot(g,false);
    uint64_t mirror=ground(g,"c1",5);g.core.feed(200,feedOf({cj("c2","porter","me",0,0,0,Other)}),g.now);g.tick();g.tick();
    uint64_t carried=g.hashed(Other,2)->slot;CHECK(g.core.caseOf(mirror)=="c1"&&g.core.caseOf(carried)=="c2");
    // A load: the same records, every slot handle different.
    for(auto& r:g.rs)r.slot=g.nextSlot++;
    auto o=g.tick();const Request* h=find(o,Op::Hello);
    CHECK(h&&o.requests.size()==1&&o.actions.empty()&&g.core.mapped()==0&&g.core.helloPending());
    CHECK(h->held.size()==1&&h->held[0].hash==Other);
    // Nothing else until it is answered; the answer keeps the carried case and the mirror on the ground is matched by place.
    g.core.feed(200,feedOf({cj("c3","ground","",60,0,0,5)}),g.now);CHECK(g.collect(2000).empty());
    g.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+cj("c2","porter","me",0,0,0,Other)+"}]}",g.now);
    g.tick();g.tick();
    CHECK(g.core.caseOf(g.hashed(Other,2)->slot)=="c2"&&g.core.caseOf(g.hashed(Crate,1)->slot)=="c1"&&g.count(Crate)==1&&g.count(Other)==1);   // the case on the ground not made again
    CHECK(act(g.actions,Action::Create)&&g.core.find("c3"));
    // A few slots changing, or many records made at once, is not a load.
    Game k("me");for(int i=0;i<8;++i)k.add(10+i,0,1,0,0,0);boot(k,false);
    k.rs[0].slot=k.nextSlot++;k.rs[1].slot=k.nextSlot++;CHECK(!find(k.tick(),Op::Hello)&&!k.core.helloPending());
    for(int i=0;i<6;++i){k.add(100+i,0,1,3,0,0);}
    CHECK(!find(k.tick(),Op::Hello)&&!k.core.helloPending());
    // Continue from the title: the same save, every handle the same, only the porter entity new (live 2026-12-03).
    Game w("me");for(int i=0;i<8;++i)w.add(10+i,0,1,0,0,0);boot(w,false);w.tick();
    CHECK(!find(w.tick(),Op::Hello));w.world=0x6000;
    {auto o2=w.tick();CHECK(find(o2,Op::Hello)&&w.core.helloPending());}
    // The same save loaded twice: the same handles and the same porter entity, only the game's loading screen counted (live 2026-12-05).
    // A mapped ground case must not be reported gone then; the ledger is asked again.
    {Game v("me");boot(v);ground(v,"cg",5);
     CHECK(v.core.find("cg"));
     v.logs.clear();v.actions.clear();
     v.loads=1;auto o3=v.tick();
     bool logged=false;for(auto& l:v.logs)if(l.find("a load was detected")!=std::string::npos)logged=true;
     CHECK(logged&&v.core.helloPending()&&find(o3,Op::Hello)&&!find(o3,Op::Gone));
     for(int i=0;i<4;++i){auto o4=v.tick();CHECK(!find(o4,Op::Gone));}
     // No further loading screen: no further load.
     v.logs.clear();v.tick();CHECK(v.logs.empty());}
    // An unknown porter (0) is not another world.
    Game u("me");for(int i=0;i<8;++i)u.add(10+i,0,1,0,0,0);boot(u,false);u.world=0;CHECK(!find(u.tick(),Op::Hello)&&!u.core.helloPending());
    // A load from almost nothing (a menu) to a world.
    Game m("me");m.add(1,0,1,0,0,0);boot(m,false);m.rs.clear();m.tick();
    for(int i=0;i<6;++i){m.add(20+i,0,1,0,0,0);}
    CHECK(find(m.tick(),Op::Hello));
}
static void life(){
    Game g("me");boot(g);g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();
    Record* r=g.hashed(Crate,2);CHECK(r&&g.collect(6000).empty());   // as the ledger has it: nothing
    r->life[0]=0.8f;auto reqs=g.collect(200);const Request* l=find(reqs,Op::Life);
    CHECK(l&&l->lives.size()==1&&l->lives[0].id=="c1"&&l->lives[0].life[0]==0.8f);
    r->life[0]=0.6f;CHECK(g.collect(3000).empty());                 // at most every 5 s
    reqs=g.collect(2500);l=find(reqs,Op::Life);CHECK(l&&l->lives[0].life[0]==0.6f);
}
static void lifeAuthority(){
    CHECK(Config{}.setLife);
    Game a("ann");boot(a);
    a.core.feed(200,feedOf({cj("c1","porter","ann",0,0,0),cj("c2","porter","ann",0,0,0,Other)}),a.now);
    a.tick();a.tick();
    auto s=a.hashed(Crate,2)->slot,t=a.hashed(Other,2)->slot;
    a.rec(s)->life[0]=0.75f;a.rec(s)->life[1]=0.25f;a.rec(t)->life[0]=0.5f;
    auto out=a.tick();auto q=find(out,Op::Life);
    CHECK(q&&q->lives.size()==2&&!has(out,Action::SetLife)); // one batch; the holder's game is the source
    CHECK(a.rec(s)->life[0]==0.75f&&a.rec(s)->life[1]==0.25f&&a.rec(t)->life[0]==0.5f);
    a.rec(s)->life[0]=0.625f;CHECK(!find(a.collect(3000),Op::Life));
    auto reqs=a.collect(2200);q=find(reqs,Op::Life);CHECK(q&&q->lives.size()==1&&q->lives[0].life[0]==0.625f);
    CHECK(!act(a.actions,Action::SetLife));

    Game b("bob");boot(b);auto bs=ground(b,"c1",8);
    auto c=json::parse(cj("c1","ground","",8,0,0,Crate,"",2));auto life=json::Value::array();life.push(0.625);life.push(0.25);c.set("life",life);
    b.core.feed(200,feedOf({c.dump()}),b.now);out=b.tick();auto action=act(out.actions,Action::SetLife);
    CHECK(action&&action->slot==bs&&action->index==b.rec(bs)->index&&action->life[0]==0.625f&&action->life[1]==0.25f);
    CHECK(b.rec(bs)->life[0]==0.625f&&b.rec(bs)->life[1]==0.25f&&!find(out,Op::Life));
    CHECK(!has(b.tick(),Action::SetLife));
    // Far from the porter a lower local value is neither written upward nor reported.
    b.rec(bs)->life[0]=0.25f;auto reqs2=b.collect(8000);
    CHECK(!find(reqs2,Op::Life)&&b.rec(bs)->life[0]==0.25f);
    Config off;off.setLife=false;Game disabled("bob",off);boot(disabled);auto ds=ground(disabled,"c1",8);
    disabled.rec(ds)->life[0]=0.25f;CHECK(!has(disabled.tick(),Action::SetLife));
}
// On the ground condition only goes down: the worn game reports once, the other lowers to it, nothing is written upward.
static void groundWear(){
    Game a("ann"),b("bob");boot(a);boot(b);
    auto sa=ground(a,"c1",1),sb=ground(b,"c1",1);   // porter at 0,0,0: within lifeRange; the ledger has [1,0.5]
    a.actions.clear();b.actions.clear();
    a.rec(sa)->life[0]=0.75f;
    auto reqs=a.collect(300);const Request* l=find(reqs,Op::Life);
    CHECK(l&&l->lives.size()==1&&l->lives[0].id=="c1"&&l->lives[0].life[0]==0.75f&&l->lives[0].life[1]==0.5f);
    CHECK(!act(a.actions,Action::SetLife));
    a.rec(sa)->life[0]=0.5f;reqs=a.collect(2000);CHECK(!find(reqs,Op::Life));   // at most every lifeEveryMs
    reqs=a.collect(4000);l=find(reqs,Op::Life);CHECK(l&&l->lives[0].life[0]==0.5f);
    reqs=a.collect(12000);CHECK(!find(reqs,Op::Life)&&!act(a.actions,Action::SetLife));   // equal: reported once
    // The other game follows the ledger down, once.
    auto c=json::parse(cj("c1","ground","",1,0,0));auto life=json::Value::array();life.push(0.5);life.push(0.5);c.set("life",life);c.set("changed",json::Value(int64_t(5)));
    b.core.feed(200,feedOf({c.dump()}),b.now);b.run(300);
    CHECK(b.rec(sb)->life[0]==0.5f);
    size_t n=0;for(auto& x:b.actions)if(x.kind==Action::SetLife)++n;
    CHECK(n==1&&!find(b.collect(12000),Op::Life));
    n=0;for(auto& x:b.actions)if(x.kind==Action::SetLife)++n;CHECK(n==1);
    // A copy that is lower than the ledger is reported, never raised.
    b.actions.clear();b.rec(sb)->life[0]=0.25f;reqs=b.collect(6000);l=find(reqs,Op::Life);
    CHECK(l&&l->lives[0].life[0]==0.25f&&!act(b.actions,Action::SetLife)&&b.rec(sb)->life[0]==0.25f);
    // What is in it is worn down too (the second value): said as well, and not made whole again; a container that is better here than there is written down with it.
    b.now+=6000;b.actions.clear();b.rec(sb)->life[1]=0.4f;reqs=b.collect(6000);l=find(reqs,Op::Life);CHECK(l&&l->lives[0].life[0]==0.25f&&l->lives[0].life[1]==0.4f&&!act(b.actions,Action::SetLife)&&b.rec(sb)->life[1]==0.4f);
    // A copy made for the ledger starts at the game's default: written once (here upward), never reported as wear.
    {Game m("mia");boot(m);m.core.feed(200,feedOf({cj("c1","ground","",1,0,0)}),m.now);m.tick();
     Record* made=m.hashed(Crate,1);CHECK(made);if(made){made->life[0]=0.25f;made->life[1]=0.5f;}
     auto rq=m.collect(300);n=0;for(auto& x:m.actions)if(x.kind==Action::SetLife)++n;
     CHECK(n==1&&!find(rq,Op::Life)&&m.hashed(Crate,1)->life[0]==1.0f);
     m.actions.clear();m.hashed(Crate,1)->life[0]=0.5f;rq=m.collect(6000);CHECK(find(rq,Op::Life)&&!act(m.actions,Action::SetLife));}
    // Out of reach of the case nothing is reported.
    Game d("dan");boot(d);auto sd=ground(d,"c1",30);d.rec(sd)->life[0]=0.1f;CHECK(!find(d.collect(8000),Op::Life));
}
static void initialAmounts(){
    for(bool carried:{false,true}){
        Game g("me");boot(g);
        g.core.feed(200,feedOf({cj("c1",carried?"porter":"ground",carried?"me":"",8,0,0,Crate,"",1,0,25)}),g.now);
        auto out=g.tick();CHECK(!has(out,Action::SetAmount)); // wait for a record, never guess its slot
        auto r=g.hashed(Crate);CHECK(r&&r->amount==0);auto slot=r->slot;
        out=g.tick();auto a=act(out.actions,Action::SetAmount);
        CHECK(a&&a->id=="c1"&&a->slot==slot&&a->index==g.rec(slot)->index&&a->amount==25);
        CHECK(g.rec(slot)->amount==25&&!find(out,Op::Life)); // default was not reported back before the write
        g.rec(slot)->amount=12;out=g.tick();CHECK(!has(out,Action::SetAmount)&&g.rec(slot)->amount==12);
        if(carried){auto q=find(out,Op::Life);CHECK(q&&q->lives[0].amount==12);}
    }
    Game zero("me");boot(zero);ground(zero,"c1",8);CHECK(!act(zero.actions,Action::SetAmount));
    Game full("me");boot(full);full.refuseAdd=true;
    full.core.feed(200,feedOf({cj("c1","porter","me",8,0,0,Crate,"",1,0,25)}),full.now);full.tick();
    full.core.addFailed("c1",full.now);full.tick();auto out=full.tick();auto a=act(out.actions,Action::SetAmount);
    CHECK(a&&a->amount==25&&full.hashed(Crate,1)->amount==25);
}
static void giving(){
    Game g("me");boot(g);g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();
    uint64_t s=g.hashed(Crate,2)->slot;
    auto q=g.core.give(s,"bob","porter",g.now);
    CHECK(q&&q->op==Op::Give&&q->id=="c1"&&q->to=="bob"&&q->fromWhere=="porter"&&q->fromHolder=="me");
    CHECK(!g.core.give(s,"bob","porter",g.now));   // one move at a time
    g.core.reply(q->tag,200,okOf(cj("c1","porter","bob",0,0,0,Crate,"",3)),g.now);
    auto o=g.tick();CHECK(has(o,Action::Delete)&&g.count(Crate)==0);   // now bob's: this copy goes
}
// A give by the receiver's relay id, and a refused give: the case stays on the giver's back and he is told once.
static void givingRefused(){
    {auto f=parseFeed(R"({"format":1,"on":true,"me":"acct-1","version":3,"full":true,"more":false,"wait_ms":3000,"cases":[],"removed":[]})");CHECK(f.read&&f.me=="acct-1");}
    Game g("me");boot(g);g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();
    uint64_t s=g.hashed(Crate,2)->slot;
    auto q=g.core.give(s,"","porter",g.now);CHECK(q);
    q->toRelay="00000000000000b2";
    auto j=json::parse(body(*q));CHECK(j.get("op").string()=="give"&&j.get("to_relay").string()=="00000000000000b2"&&!j.has("to")&&j.get("dest").string()=="porter");
    g.core.reply(q->tag,403,R"({"format":1,"code":"far","case":)"+cj("c1","porter","me",0,0,0)+"}",g.now);
    auto o=g.tick();
    CHECK(g.notices.size()==1&&g.notices[0].find("too far")!=std::string::npos);   // told once
    CHECK(!has(o,Action::Delete)&&g.count(Crate)==1);                              // still on his back
    g.tick();g.tick();CHECK(g.notices.size()==1&&g.count(Crate)==1);
    // 409: it moved meanwhile (the ledger gave it to somebody else): told, and this copy goes with the ledger's answer.
    Game m("me");boot(m);m.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),m.now);m.tick();m.tick();
    auto r=m.core.give(m.hashed(Crate,2)->slot,"","porter",m.now);CHECK(r);
    m.core.reply(r->tag,409,R"({"format":1,"code":"moved","case":)"+cj("c1","porter","cy",0,0,0)+"}",m.now);
    m.tick();CHECK(m.notices.size()==1&&m.count(Crate)==0);
}
// A take the server keeps refusing (a native take from a MULE post; live 2026-12): the item stays on his back, the take is asked
// again later each time (never every few seconds), he is told once, and an answer of 200 ends it.
static void takeRefusedBacksOff(){
    Game g("me");boot(g);
    g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);g.tick();g.tick();
    uint64_t s=g.hashed(Crate,2)->slot;
    g.core.feed(200,feedOf({cj("c1","shelf","me",0,0,0,Crate,"",2)}),g.now);   // the MULE delivered it; the game's record is still on his back
    std::vector<uint64_t> at;int takes=0;
    for(int k=0;k<200000&&takes<8;++k){
        auto o=g.tick(1000);const Request* q=find(o,Op::Take);
        if(q){++takes;at.push_back(g.now);g.core.reply(q->tag,403,R"({"format":1,"code":"far","case":)"+cj("c1","shelf","me",0,0,0)+"}",g.now);}}
    CHECK(takes>=8);
    if(takes>=8){
        CHECK(at[1]-at[0]>=15000&&at[2]-at[1]>=30000&&at[3]-at[2]>=60000);   // 15 s, then twice as long each time
        CHECK(at[7]-at[6]<=300000+1000);                                      // up to 5 minutes, no longer
    }
    int told=0;for(auto& n:g.notices)if(n.find("would not take note")!=std::string::npos)++told;
    CHECK(told==1);
    CHECK(g.rec(s)&&g.count(Crate)==1);                                       // never taken from him
    bool logged=false;for(auto& l:g.logs)if(l.find("keeps refusing the take")!=std::string::npos)logged=true;CHECK(logged);
}
// Live ms4: this game's own MULEs carry off the copy of a ground case that another game's camp shows, into a MULE post (carrier 9) or
// onto a carrier that is not the porter. A copy that left the ground while the porter is far from the case is not their take
// (the server refuses it as far, every 15 s for the whole run); one that left it while they stand by it still is.
static void groundCopyMovedByGame(){
    for(uint8_t carrier:{uint8_t(9),uint8_t(7),mod::cargo::CarrierPlayer}){
        for(bool near:{false,true}){
            Game g("me");boot(g);
            uint64_t s=ground(g,"c2",20);if(!s)continue;
            g.porter=near?std::array<double,3>{22,0,0}:std::array<double,3>{300,0,0};
            g.set(s,2,90,0,0);g.rec(s)->carrier=carrier;g.rec(s)->carrierId=0x8bf6;
            bool took=false;int logged=0;
            for(int k=0;k<60;++k){auto o=g.tick(1000);if(find(o,Op::Take))took=true;}
            for(auto& l:g.logs)if(l.find("not reported as a take")!=std::string::npos)++logged;
            CHECK(took==near);
            CHECK(logged==(near?0:1));          // said once
            CHECK(g.rec(s));                    // never deleted
        }
    }
}
static void amounts(){
    auto show=[](const char* where,const char* holder,float amount){return cj("c1",where,holder,5,0,0,Crate,"",1,0,amount);};
    auto r=parseReply(200,okOf(show("ground","",125.5f)));CHECK(r.ok&&r.c.amount==125.5f);
    auto h=parseHello(200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+show("porter","me",125.5f)+"}]}");
    CHECK(h.ok&&h.answers.size()==1&&h.answers[0].c.amount==125.5f);
    for(const auto* amount:{"-1","1000001","null","true","\"5\"","[]","1e309"}){
        auto v=json::parse(show("ground","",0));v.erase("amount"); // reject malformed quantities in replies and feeds
        std::string c=v.dump();c.insert(c.size()-1,std::string(",\"amount\":")+amount);
        CHECK(!parseReply(200,okOf(c)).hasCase&&parseFeed(feedOf({c})).cases.empty());}
    // A new case sends the record's current amount, including a later change while settling.
    Game made("me");boot(made);auto slot=made.add(Crate,7,1,5,0,0);made.rec(slot)->amount=150;
    CHECK(made.collect(500).empty());made.rec(slot)->amount=125.5f;
    auto reqs=made.collect(1500);auto q=find(reqs,Op::Make);
    CHECK(q&&q->amount==125.5f&&json::parse(body(*q)).get("amount").real()==125.5);
    // Both creation paths, including a failed add falling back to ground, carry the ledger amount.
    Game groundCase("me");boot(groundCase);groundCase.core.feed(200,feedOf({show("ground","",125.5f)}),groundCase.now);
    auto out=groundCase.tick();auto a=act(out.actions,Action::Create);CHECK(a&&a->amount==125.5f);
    Game carried("me");boot(carried);carried.core.feed(200,feedOf({show("porter","me",125.5f)}),carried.now);
    out=carried.tick();a=act(out.actions,Action::AddToPorter);CHECK(a&&a->amount==125.5f);carried.tick();
    CHECK(carried.collect(6000).empty());
    Game full("me");boot(full);full.refuseAdd=true;full.core.feed(200,feedOf({show("porter","me",125.5f)}),full.now);full.tick();
    full.core.addFailed("c1",full.now);out=full.tick();a=act(out.actions,Action::Create);CHECK(a&&a->atFeet&&a->amount==125.5f);
    // Partly used materials: unchanged life, new amount; condition and amount share the five-second limit.
    auto record=carried.hashed(Crate,2);CHECK(record);record->amount=100.25f;
    reqs=carried.collect(200);q=find(reqs,Op::Life);
    CHECK(q&&q->lives.size()==1&&q->lives[0].amount==100.25f&&q->lives[0].life[0]==1&&
          json::parse(body(*q)).get("cases").items()[0].get("amount").real()==100.25);
    record->amount=75;record->life[0]=0.8f;CHECK(carried.collect(3000).empty());
    reqs=carried.collect(2500);q=find(reqs,Op::Life);CHECK(q&&q->lives[0].amount==75&&q->lives[0].life[0]==0.8f);
    CHECK(carried.collect(5500).empty()); // unchanged amount is not reported again
    record->amount=0;reqs=carried.collect(200);q=find(reqs,Op::Life);CHECK(q&&q->lives[0].amount==0);
    auto groundRecord=groundCase.hashed(Crate,1);CHECK(groundRecord);groundRecord->amount=50;
    CHECK(!find(groundCase.collect(6000),Op::Life)); // only the holder reports amount
}


// ---- story units: one case u<mission>.<unit> for the whole group ---------------------------------------------------------
constexpr uint64_t M=100;
static std::string uid(int unit){return "u"+std::to_string(M)+"."+std::to_string(unit);}
// A unit of the order as the ledger shows it.
static std::string uj(int unit,const std::string& where,const std::string& holder,double x,double y,double z,const std::string& by="",
                      int64_t delivered=0,int64_t changed=1,uint32_t hash=Crate){
    auto t=cj(uid(unit),where,holder,x,y,z,hash,"",changed);t.pop_back();
    return t+R"(,"mission":)"+std::to_string(M)+R"(,"unit":)"+std::to_string(unit)+R"(,"flags":1,"type":1,"item":5,"by":")"+by+R"(","delivered":)"+std::to_string(delivered)+"}";
}
// A unit's record in the game: the order's id and unit tag (record +b0, +dc), its item, case type and story flag.
static uint64_t unitRec(Game& g,int unit,uint8_t loc,double x,double y,double z,uint32_t hash=Crate){
    uint64_t s=g.add(hash,5,loc,x,y,z);Record* r=g.rec(s);r->mission=M;r->unit=uint8_t(unit);r->item=5;r->type=1;r->flags=1u<<20;return s;}
static size_t countOf(const Output& o,Op op){size_t n=0;for(auto& q:o.requests)if(q.op==op)++n;return n;}
static size_t countOf(const Output& o,Action::Kind k){size_t n=0;for(auto& a:o.actions)if(a.kind==k)++n;return n;}
static Request* unitMake(Output& o,int unit){for(auto& q:o.requests)if(q.op==Op::Make&&q.id==uid(unit))return &q;return nullptr;}
static size_t units(Game& g){size_t n=0;for(auto& r:g.rs)if(r.mission==M)++n;return n;}

static void storyBodies(){
    auto f=parseFeed(feedOf({uj(2,"delivered","",1,2,3,"ann",77)}));
    CHECK(f.read&&f.cases.size()==1&&f.cases[0].unit==2&&f.cases[0].mission==M&&f.cases[0].by=="ann"&&f.cases[0].delivered==77&&f.cases[0].flags==1&&f.cases[0].type==1&&f.cases[0].item==5);
    CHECK(parseFeed(feedOf({cj("c1","ground","",1,2,3)})).cases[0].unit==-1);
    CHECK(parseFeed(feedOf({R"({"id":"u1.2","hash":5,"where":"ground","x":0,"y":0,"z":0,"unit":64})"})).cases.empty());
    Request q;q.op=Op::Make;q.id=uid(3);q.unit=3;q.mission=M;q.hash=Crate;q.item=5;q.type=1;q.flags=1;q.life[0]=1;q.life[1]=0.5f;q.where="porter";q.at={1,2,3};q.area=226;
    auto d=json::parse(body(q));
    CHECK(d.get("op").string()=="make"&&d.get("id").string()=="u100.3"&&d.get("mission").integer()==100&&d.get("unit").integer()==3&&d.get("flags").integer()==1&&
          d.get("type").integer()==1&&d.get("item").integer()==5&&d.get("hash").integer()==Crate&&d.get("where").string()=="porter"&&!d.has("ref")&&d.get("x").real()==1);
}
static void storyTake(){
    // Ann takes the order first: every unit lands on her back, none is in the ledger, she makes each (the same item for all).
    Game a("ann");a.missions[M];boot(a);
    uint64_t s[3];for(int i=0;i<3;++i)s[i]=unitRec(a,i,2,100,100,20);
    auto o=a.tick();
    CHECK(countOf(o,Op::Make)==3&&o.requests.size()==3&&o.actions.empty());
    for(int i=0;i<3;++i){Request* q=unitMake(o,i);CHECK(q&&q->unit==i&&q->mission==M&&q->where=="porter"&&q->flags==1&&q->type==1&&q->item==5&&q->hash==Crate);
        if(q)a.core.reply(q->tag,200,okOf(uj(i,"porter","ann",0,0,0)),a.now);}
    auto reqs=a.collect(4000);
    CHECK(reqs.empty()&&a.actions.empty()&&units(a)==3);
    for(int i=0;i<3;++i)CHECK(a.core.caseOf(s[i])==uid(i)&&!a.core.mirror(s[i]));
    // Bob takes it second, with the ledger already read: his three fresh copies are removed (two carried by Ann, one lying elsewhere);
    // the lying unit is shown where it lies, with the order's tag. Nothing is made for the ledger; he is told once.
    Game b("bob");b.missions[M];boot(b);
    b.core.feed(200,feedOf({uj(0,"porter","ann",0,0,0),uj(1,"porter","ann",0,0,0),uj(2,"ground","",9,0,0)}),b.now);
    uint64_t t[3];for(int i=0;i<3;++i)t[i]=unitRec(b,i,2,100,100,20);
    o=b.tick();
    CHECK(countOf(o,Action::Delete)==3&&countOf(o,Op::Make)==0&&units(b)==1&&b.notices==std::vector<std::string>{"ann already has it"});
    const Action* c=act(o.actions,Action::Create);
    CHECK(c&&c->unit==2&&c->mission==M&&c->at[0]==9&&c->hash==Crate&&c->item==5&&c->type==1&&c->flags==1&&c->id==uid(2));
    reqs=b.collect(4000);CHECK(reqs.empty()&&units(b)==1&&b.hashed(Crate,1)&&b.core.caseOf(b.hashed(Crate,1)->slot)==uid(2)&&b.core.mirror(b.hashed(Crate,1)->slot));
    (void)t;
    // The copies come first, the ledger is read later: the make is answered with the case that exists, and the copy goes.
    Game c2("bob");c2.missions[M];boot(c2);
    for(int i=0;i<2;++i)unitRec(c2,i,2,100,100,20);
    o=c2.tick();CHECK(countOf(o,Op::Make)==2);
    c2.core.reply(unitMake(o,0)->tag,200,existingOf(uj(0,"porter","ann",0,0,0)),c2.now);
    c2.core.reply(unitMake(o,1)->tag,200,existingOf(uj(1,"delivered","",5,0,0,"ann",50)),c2.now);
    o=c2.tick();CHECK(countOf(o,Action::Delete)==2&&units(c2)==0&&c2.notices==std::vector<std::string>{"ann already has it"});
    // Delivered units: fresh copies go too (a delivered unit becomes his arrived copy at the destination instead).
    Game d("bob");d.missions[M];boot(d);d.core.feed(200,feedOf({uj(0,"delivered","",5,0,0,"ann",50),uj(1,"delivered","",5,0,0,"ann",50)}),d.now);
    unitRec(d,0,2,100,100,20);unitRec(d,1,2,100,100,20);o=d.tick();CHECK(countOf(o,Action::Delete)==2&&countOf(o,Op::Make)==0&&units(d)==0&&d.notices.empty());
    // A unit that is no case of the order (the bomb in the locker) is each game's own: taken out it is not made for the ledger, and
    // it stays when an older ledger says a friend has it.
    {Game f("bob");f.missions[M].own.insert(9);boot(f);unitRec(f,0,2,100,100,20);const uint64_t own=unitRec(f,9,2,100,100,20);
     o=f.tick();CHECK(countOf(o,Op::Make)==1&&unitMake(o,0)&&!unitMake(o,9));
     f.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","bob",0,0,0)),f.now);
     f.core.feed(200,feedOf({uj(0,"porter","bob",0,0,0),uj(9,"porter","ann",0,0,0)}),f.now);
     CHECK(f.collect(4000).empty()&&f.actions.empty()&&units(f)==2&&f.core.caseOf(own).empty()&&f.notices.empty());
     f.rs.pop_back();CHECK(f.collect(4000).empty()&&f.actions.empty());}   // got rid of: nobody is told
    // A game that does not have the order under way makes nothing of its units and removes none.
    Game e("cee");boot(e);e.core.feed(200,feedOf({uj(0,"ground","",9,0,0)}),e.now);
    unitRec(e,1,2,100,100,20);o=e.tick();CHECK(o.requests.empty()&&o.actions.empty());CHECK(e.collect(4000).empty()&&e.actions.empty()&&units(e)==1);
}
static void storyMapping(){
    // Units are matched by (mission, unit), never by item: three units of one item, one record, two cases the ledger gives to this porter.
    Game g("me");g.missions[M];boot(g);
    g.core.feed(200,feedOf({uj(1,"porter","me",0,0,0),uj(2,"porter","me",0,0,0)}),g.now);
    uint64_t s=unitRec(g,2,2,100,100,20);
    auto o=g.tick();
    CHECK(g.core.caseOf(s)==uid(2)&&countOf(o,Op::Make)==0&&countOf(o,Action::Delete)==0);
    // The other has no record: shown at his feet with the order's tag, and set down there in the ledger.
    const Action* c=act(o.actions,Action::Create);const Request* p=find(o,Op::Put);
    CHECK(c&&c->id==uid(1)&&c->atFeet&&c->unit==1&&c->mission==M&&c->flags==1&&c->type==1&&p&&p->id==uid(1)&&p->where=="ground"&&p->fromWhere=="porter");
    CHECK(!act(o.actions,Action::AddToPorter));
}
static void storyDown(){
    // Ann sets a unit down: it is set down in the ledger; in Bob's game it appears with the order's tag; Bob picks it up.
    Game a("ann");a.missions[M];boot(a);uint64_t s=unitRec(a,1,2,100,100,20);
    auto o=a.tick();a.core.reply(unitMake(o,1)->tag,200,okOf(uj(1,"porter","ann",0,0,0)),a.now);a.tick();
    a.set(s,1,100,100,20);CHECK(a.collect(3000).empty());   // still at its carry-frame place
    a.set(s,1,8,0,0);auto reqs=a.collect(1500);const Request* p=find(reqs,Op::Put);
    CHECK(p&&p->id==uid(1)&&p->where=="ground"&&p->at[0]==8&&p->fromWhere=="porter"&&p->fromHolder=="ann"&&reqs.size()==1);
    a.core.reply(p->tag,200,okOf(uj(1,"ground","",8,0,0)),a.now);CHECK(a.collect(3000).empty()&&a.core.caseOf(s)==uid(1));
    Game b("bob");b.missions[M];boot(b);
    b.core.feed(200,feedOf({uj(1,"ground","",8,0,0)}),b.now);
    o=b.tick();const Action* c=act(o.actions,Action::Create);
    CHECK(c&&c->id==uid(1)&&c->unit==1&&c->mission==M&&c->type==1&&c->flags==1&&c->item==5&&c->hash==Crate&&c->at[0]==8&&!c->atFeet);
    reqs=b.collect(3000);CHECK(reqs.empty()&&units(b)==1);
    Record* r=b.hashed(Crate,1);CHECK(r&&r->mission==M&&r->unit==1&&b.core.caseOf(r->slot)==uid(1)&&b.core.mirror(r->slot));
    uint64_t bs=r->slot;b.set(bs,2,100,100,20);o=b.tick();const Request* t=find(o,Op::Take);
    CHECK(t&&t->id==uid(1)&&t->fromWhere=="ground");
    b.core.reply(t->tag,200,okOf(uj(1,"porter","bob",8,0,0)),b.now);CHECK(b.collect(3000).empty()&&b.hashed(Crate,2)&&b.core.caseOf(bs)==uid(1));
    // Ann's copy follows the ledger: it is Bob's now.
    a.core.feed(200,feedOf({uj(1,"porter","bob",8,0,0,"",0,5)}),a.now);o=a.tick();CHECK(countOf(o,Action::Delete)==1&&units(a)==0);
    // A game without the order has none of it.
    Game c3("cee");c3.core.feed(200,feedOf({uj(1,"ground","",8,0,0)}),c3.now);boot(c3);CHECK(c3.collect(3000).empty()&&c3.actions.empty()&&c3.rs.size()==4);
}
static void arrivalAfterHandin(){
    const mod::orders::Order open{120,mod::orders::Progress,2,0};
    auto complete=open;complete.result=mod::orders::Completed;
    auto stopped=open;stopped.state=mod::orders::Available;
    auto standard=open;standard.detail=2;
    CHECK(arrivalOrderUnderWay({open},120));
    CHECK(!arrivalOrderUnderWay({complete},120));
    CHECK(!arrivalOrderUnderWay({stopped},120));
    CHECK(!arrivalOrderUnderWay({standard},120));
    CHECK(!arrivalOrderUnderWay({open,complete},120));
    CHECK(!arrivalOrderUnderWay({open},130));
    CHECK(!arrivalOrderUnderWay({},120));
}
static void storyDeliver(){
    // Ann hands a unit in at her terminal: her row turns delivered, the ledger is told (from porter Ann), her own record is left to the game.
    Game a("ann");a.missions[M];boot(a);uint64_t s=unitRec(a,1,2,100,100,20);
    auto o=a.tick();a.core.reply(unitMake(o,1)->tag,200,okOf(uj(1,"porter","ann",0,0,0)),a.now);a.tick();
    a.missions[M].delivered.insert(1);o=a.tick();const Request* d=find(o,Op::Deliver);
    CHECK(d&&d->id==uid(1)&&d->fromWhere=="porter"&&d->fromHolder=="ann"&&o.requests.size()==1&&countOf(o,Action::Delete)==0&&a.core.caseOf(s).empty());
    a.core.reply(d->tag,200,okOf(uj(1,"delivered","",0,0,0,"ann",9)),a.now);
    CHECK(a.collect(5000).empty()&&units(a)==1&&a.actions.empty());                // told once; her record stays, no copy made, none removed
    a.rs.pop_back();CHECK(a.collect(8000).empty());                                // and when the game removes it: nothing more
    // The record may leave first (the hand-in), the row turn delivered a moment later: delivered, not shown again, not gone.
    Game f("ann");f.missions[M];boot(f);unitRec(f,2,2,100,100,20);o=f.tick();f.core.reply(unitMake(o,2)->tag,200,okOf(uj(2,"porter","ann",0,0,0)),f.now);f.tick();
    f.rs.pop_back();CHECK(f.collect(2000).empty());f.missions[M].delivered.insert(2);o=f.tick();CHECK(find(o,Op::Deliver)&&!find(o,Op::Gone)&&!find(o,Op::Lose));
    f.core.reply(find(o,Op::Deliver)->tag,200,okOf(uj(2,"delivered","",0,0,0,"ann",9)),f.now);CHECK(f.collect(9000).empty()&&f.actions.empty());
    // A staged hand-in: set down at the terminal (the ledger has it on the ground), then the row turns delivered: taken back and delivered.
    Game g("ann");g.missions[M];boot(g);uint64_t gs=unitRec(g,3,2,100,100,20);o=g.tick();g.core.reply(unitMake(o,3)->tag,200,okOf(uj(3,"porter","ann",0,0,0)),g.now);g.tick();
    g.set(gs,1,100,100,20);g.run(500);g.set(gs,1,2,0,0);auto reqs=g.collect(1500);const Request* put=find(reqs,Op::Put);CHECK(put);
    g.core.reply(put->tag,200,okOf(uj(3,"ground","",2,0,0)),g.now);g.run(500);
    g.missions[M].delivered.insert(3);o=g.tick();const Request* take=find(o,Op::Take);CHECK(take&&take->id==uid(3)&&take->fromWhere=="ground"&&!find(o,Op::Put));
    g.core.reply(take->tag,200,okOf(uj(3,"porter","ann",2,0,0,"",0,5)),g.now);o=g.tick();CHECK(find(o,Op::Deliver)&&!find(o,Op::Put)&&!find(o,Op::Take)&&countOf(o,Action::Delete)==0);
    // The last hand-in completes the order: it leaves the orders under way before its row reads delivered (live, sl2). Completed: delivered.
    Game h("ann");h.missions[M];boot(h);unitRec(h,0,2,100,100,20);o=h.tick();h.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","ann",0,0,0)),h.now);h.tick();
    h.rs.pop_back();h.missions.erase(M);h.completed.insert(M);o=h.tick();const Request* hd=find(o,Op::Deliver);CHECK(hd&&hd->id==uid(0)&&!find(o,Op::Gone)&&!find(o,Op::Lose));
    h.core.reply(hd->tag,200,okOf(uj(0,"delivered","",0,0,0,"ann",9)),h.now);CHECK(h.collect(9000).empty());
    // During the scenes after it (live st54: the friends waited ten minutes at the terminal): said once, with no action; a refusal is asked
    // again later; an order not completed here says nothing, and neither does a friend's case.
    {Game S("ann");S.missions[M];boot(S);unitRec(S,0,2,100,100,20);o=S.tick();S.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","ann",0,0,0)),S.now);S.tick();
     const auto scene=[&](const std::set<uint64_t>& done){S.now+=250;auto q=S.core.sceneTick(done,S.now);CHECK(q.actions.empty());return q;};
     CHECK(scene({}).requests.empty()&&scene({M+1}).requests.empty());
     o=scene({M});CHECK(o.requests.size()==1&&o.requests[0].op==Op::Deliver&&o.requests[0].id==uid(0)&&o.log.size()==1);   // MUTANT_CASELEDGER_SCENE_SILENT
     if(!o.requests.empty()){CHECK(scene({M}).requests.empty());S.core.reply(o.requests[0].tag,200,okOf(uj(0,"delivered","",0,0,0,"ann",9)),S.now);}
     for(int i=0;i<40;++i)CHECK(scene({M}).requests.empty());
     S.rs.pop_back();S.missions.erase(M);S.completed.insert(M);CHECK(S.collect(9000).empty());}
    // The last hand-in while the ledger is not ticking (live st11: the terminal menu, the order's scenes and the private room
    // gate it), then a load: the first ticks after it see the order completed and the units gone. They are delivered; never
    // made again at his feet (put), never lost or gone.
    {Game L("ann");L.missions[M];boot(L);unitRec(L,0,2,100,100,20);unitRec(L,3,2,100,100,20);o=L.tick();
     L.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","ann",0,0,0)),L.now);L.core.reply(unitMake(o,3)->tag,200,okOf(uj(3,"porter","ann",0,0,0)),L.now);L.tick();
     L.rs.pop_back();L.rs.pop_back();L.missions.erase(M);L.completed.insert(M);L.loads=1;L.now+=600000;
     std::vector<Request> all;auto tickAll=[&](int n){for(int i=0;i<n;++i){auto q=L.tick();for(auto& r:q.requests){all.push_back(r);
         if(r.op==Op::Hello)L.core.reply(r.tag,200,noAnswers(),L.now);
         else if(r.op==Op::Deliver)L.core.reply(r.tag,200,okOf(uj(r.id==uid(0)?0:3,"delivered","",0,0,0,"ann",9)),L.now);}}};
     tickAll(60);
     int delivers=0,bad=0;for(auto& r:all){if(r.op==Op::Deliver)++delivers;if(r.op==Op::Put||r.op==Op::Gone||r.op==Op::Lose)++bad;}
     CHECK(delivers==2&&bad==0);
     int made=0;for(auto& a:L.actions)if(a.kind==Action::Create||a.kind==Action::AddToPorter)++made;CHECK(made==0);}
    // Left without completing (abandoned, failed): nothing is said about its units.
    Game k("ann");k.missions[M];boot(k);unitRec(k,0,2,100,100,20);o=k.tick();k.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","ann",0,0,0)),k.now);k.tick();
    k.rs.pop_back();k.missions.erase(M);CHECK(k.collect(9000).empty());

    // Bob's game: his copy of the unit lies where it was set down; Ann delivers; his copy goes. The destination is far: no arrived copy yet.
    Game b("bob");b.missions[M].hasDestination=true;b.missions[M].destination={200,0,0};boot(b);
    b.core.feed(200,feedOf({uj(1,"ground","",3,0,0)}),b.now);b.run(300);
    Record* r=b.hashed(Crate,1);CHECK(r&&b.core.caseOf(r->slot)==uid(1));
    b.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9,5)}),b.now);o=b.tick();
    CHECK(b.core.deliveredByOthers()==std::set<std::pair<uint64_t,int>>({{M,1}}));   // the early finish counts it as not missing
    CHECK(a.core.deliveredByOthers().empty());                                      // Ann's own hand-in is not another porter's
    CHECK(countOf(o,Action::Delete)==1&&units(b)==0&&countOf(o,Action::Arrive)==0);
    CHECK(b.collect(5000).empty()&&b.actions.size()==2);                          // (the create and the delete); nothing is reported
    // He walks to within 60 m of the destination: the arrived copy is made there, once, and is never reported to the ledger.
    b.porter={150,0,0};o=b.tick();const Action* ar=act(o.actions,Action::Arrive);
    CHECK(ar&&ar->id==uid(1)&&ar->unit==1&&ar->mission==M&&ar->type==1&&ar->flags==1&&ar->item==5&&ar->hash==Crate&&std::fabs(ar->at[0]-200)<2&&std::fabs(ar->at[2])<2&&std::fabs(ar->at[1])<1e-9&&ar->goal==std::array<double,3>{200,0,0});
    reqs=b.collect(30000);CHECK(reqs.empty()&&countOf(o,Action::Delete)==0&&units(b)==1&&b.actions.size()==3);
    Record* arrived=b.hashed(Crate,1);CHECK(arrived&&b.core.caseOf(arrived->slot).empty());
    // He picks it up to hand it in: still his paperwork; the ledger is told nothing, the copy is not removed.
    CHECK(b.core.withPorter(M).empty());   // it lies there, he has still to pick it up
    b.set(arrived->slot,2,100,100,20);CHECK(b.collect(10000).empty()&&b.hashed(Crate,2));
    CHECK(b.core.withPorter(M)==std::set<int>({1})&&b.core.withPorter(M+1).empty());
    // The row turns delivered here (the hand-in): the game takes the record; nothing is made again or said.
    b.missions[M].delivered.insert(1);b.rs.erase(b.rs.begin()+long(b.rs.size()-1));CHECK(b.collect(15000).empty()&&units(b)==0&&b.actions.size()==3);
    // A porter who already handed it in here gets no arrived copy; one whose destination is unknown, or whose order is not under way, neither.
    Game x("bob");x.missions[M].hasDestination=true;x.missions[M].destination={20,0,0};x.missions[M].delivered.insert(1);boot(x);
    x.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),x.now);CHECK(x.collect(3000).empty()&&x.actions.empty());
    Game y("bob");y.missions[M];boot(y);y.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),y.now);CHECK(y.collect(3000).empty()&&y.actions.empty());
    Game z("bob");boot(z);z.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),z.now);CHECK(z.collect(3000).empty()&&z.actions.empty());
    // The arrived copy is made again when the game lost it before the hand-in (and only after the pause), not while it still lies there.
    Game w("bob");w.missions[M].hasDestination=true;w.missions[M].destination={20,0,0};boot(w);w.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),w.now);
    w.tick();CHECK(w.actions.size()==1&&w.actions[0].kind==Action::Arrive);
    w.run(2000);w.rs.erase(w.rs.begin()+long(w.rs.size()-1));w.run(5000);CHECK(w.actions.size()==1);w.run(6000);CHECK(w.actions.size()==2&&w.actions[1].kind==Action::Arrive);
    // The order completes here: the arrived copy the ledger shows for the delivered unit is this game's own
    // paperwork and goes under the ledger's own record identity, only after Tick::completed proves completion
    // (live C1, order 120: the host kept units 1 and 2 after the terminal chain).
    {Game c("bob");c.missions[M].hasDestination=true;c.missions[M].destination={20,0,0};boot(c);
     c.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),c.now);
     auto o=c.tick();CHECK(act(o.actions,Action::Arrive));
     c.run(2000);
     Record* ar2=c.hashed(Crate,1);CHECK(ar2&&c.core.caseOf(ar2->slot).empty());
     c.missions.erase(M);c.completed.insert(M);o=c.tick();
     CHECK(countOf(o,Action::Delete)==1&&!c.hashed(Crate,1));
     {const Action* del=act(o.actions,Action::Delete);CHECK(del&&del->mission==M);}   // the order the cargo belongs to, for the order guard (orderstrip.h)
     size_t hits=0;for(auto& l:c.logs)if(l.find("arrived copy of unit 1 removed")!=std::string::npos)++hits;CHECK(hits==1);
     // Left without completing (abandoned, failed): the copy stays; only a proven completion removes it.
     Game d("bob");d.missions[M].hasDestination=true;d.missions[M].destination={20,0,0};boot(d);
     d.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),d.now);
     o=d.tick();CHECK(act(o.actions,Action::Arrive));d.run(2000);CHECK(d.hashed(Crate,1));
     d.missions.erase(M);o=d.tick();CHECK(countOf(o,Action::Delete)==0&&d.hashed(Crate,1));}
}
static void storyHello(){
    Game g("me");g.missions[M];g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,mod::cargo::KindBody,2,0,0,0);
    uint64_t s0=unitRec(g,0,2,100,100,20),s1=unitRec(g,1,2,100,100,20);unitRec(g,2,1,5,0,0);
    auto o=g.tick();const Request* h=find(o,Op::Hello);
    CHECK(h&&o.requests.size()==1&&h->held.size()==2&&h->held[0].tag==uid(0)&&h->held[1].tag==uid(1)&&h->held[0].hash==Crate);
    auto d=json::parse(body(*h));CHECK(d.get("held").items()[0].get("tag").string()=="u100.0"&&d.get("held").items()[1].get("tag").string()=="u100.1");
    g.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+uj(0,"porter","me",0,0,0)+R"(},{"i":1,"do":"remove","case":)"+uj(1,"porter","bob",0,0,0)+"}]}",g.now);
    o=g.tick();CHECK(countOf(o,Action::Delete)==1&&g.notices==std::vector<std::string>{"bob already has it"}&&g.core.caseOf(s0)==uid(0)&&g.core.caseOf(s1).empty());
    // A load: every slot is new; the carried unit is named again, by its tag, and kept.
    for(auto& r:g.rs)r.slot=g.nextSlot++;o=g.tick();h=find(o,Op::Hello);
    CHECK(h&&h->held.size()==1&&h->held[0].tag==uid(0));
    g.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+uj(0,"porter","me",0,0,0)+"}]}",g.now);
    g.tick();Record* r=g.hashed(Crate,2);CHECK(r&&r->unit==0&&g.core.caseOf(r->slot)==uid(0));
    // Delivered units are not named: handed in here.
    Game e("me");e.missions[M].delivered.insert(0);e.add(1,0,1,0,0,0);unitRec(e,0,2,100,100,20);o=e.tick();CHECK(find(o,Op::Hello)&&find(o,Op::Hello)->held.empty());
}
// The start of a game whose save has two units of the order on his back (live st16a, st28a: units 0 and 3 of order 120). The
// porter's account is not known before the hello's first answer (the runtime learns it from that answer and from the feed's
// `me`, and hands it to the core on the next tick). The courier's first read left before the hello (the place wakes it), so it
// listed neither unit (whole, 0 cases), and both answers reached the core in the same frame, the hello's first. The units the
// hello kept must stay on his back, mapped to their cases: never deleted, never made again at his feet and put on the ground.
static void storyHelloStaleFeed(){
    for(bool feedSaysMe:{false,true}){
        Game g("");g.missions[M];g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,mod::cargo::KindBody,2,0,0,0);
        uint64_t s0=unitRec(g,0,2,100,100,20),s3=unitRec(g,3,2,100,100,20,Other);
        auto o=g.tick();const Request* h=find(o,Op::Hello);
        CHECK(h&&h->held.size()==2&&h->held[0].tag==uid(0)&&h->held[1].tag==uid(3));
        if(!h)continue;
        g.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+uj(0,"porter","host",0,0,0)+R"(},{"i":1,"do":"keep","case":)"+uj(3,"porter","host",0,0,0,"",0,1,Other)+"}]}",g.now);
        std::string empty=feedOf({},"",true);
        if(feedSaysMe)empty.insert(1,R"("me":"host",)");
        g.core.feed(200,empty,g.now);
        g.me="host";   // the runtime has it now
        o=g.tick();
        CHECK(countOf(o,Action::Delete)==0&&g.count(Crate)==1&&g.count(Other)==1);
        CHECK(g.core.caseOf(s0)==uid(0)&&g.core.caseOf(s3)==uid(3));
        // The next read lists both on his porter (live: then made again at his feet, put on the ground, never delivered).
        g.core.feed(200,feedOf({uj(0,"porter","host",0,0,0,"",0,2),uj(3,"porter","host",0,0,0,"",0,2,Other)}),g.now);
        auto reqs=g.collect(15000);
        CHECK(!act(g.actions,Action::Delete)&&!act(g.actions,Action::Create)&&!find(reqs,Op::Put)&&!find(reqs,Op::Gone));
        CHECK(g.core.caseOf(s0)==uid(0)&&g.core.caseOf(s3)==uid(3)&&g.core.find(uid(0))&&g.core.find(uid(0))->where=="porter");
    }
    // A whole feed that does not list a case another porter holds still drops it (the rule the account guards is kept).
    Game o("me");o.missions[M];boot(o);o.core.feed(200,feedOf({uj(1,"porter","bob",0,0,0)}),o.now);o.tick();CHECK(o.core.find(uid(1)));
    o.core.feed(200,feedOf({},"",true),o.now);o.tick();CHECK(!o.core.find(uid(1)));
}
static void storyVanish(){
    // A unit that leaves his back without its row delivered is not `gone` (the group's unit lives on): shown again at his feet after a pause.
    Game g("me");g.missions[M];boot(g);unitRec(g,1,2,100,100,20);auto o=g.tick();g.core.reply(unitMake(o,1)->tag,200,okOf(uj(1,"porter","me",0,0,0)),g.now);g.tick();
    g.rs.pop_back();g.porter={4,5,6};auto reqs=g.collect(5000);CHECK(reqs.empty()&&g.actions.empty());
    reqs=g.collect(2000);const Request* p=find(reqs,Op::Put);const Action* c=act(g.actions,Action::Create);
    CHECK(p&&p->id==uid(1)&&p->where=="ground"&&c&&c->atFeet&&c->unit==1&&c->mission==M&&c->flags==1&&!act(g.actions,Action::AddToPorter));
    // A unit lying in the world that the game removes: not `gone` either; shown again.
    Game h("me");h.missions[M];boot(h);h.core.feed(200,feedOf({uj(1,"ground","",5,0,0)}),h.now);h.run(500);h.rs.pop_back();
    reqs=h.collect(500);CHECK(!find(reqs,Op::Gone));h.run(12000);CHECK(units(h)==1);
}
// H7a recorded field values: back/hands (Player), truck 131083, bike/cart actor ids, terminal
// private/shared slots (both TerminalShelf), an online terminal's private locker (Terminal 7, live), private room 0x38000, and location-9 terminal storage.
static void storagePlaces(){
    struct Row {uint8_t loc,type;uint32_t id;const char* where;const char* carrier;};
    for(auto row:{Row{2,3,131083,"vehicle","131083"},Row{2,4,131084,"vehicle","131084"},
                  Row{2,2,73729,"cart","73729"},Row{2,14,0x36001,"shelf","locker"},
                  Row{2,14,0x36002,"shelf","locker"},Row{2,7,0x8bc8,"shelf","locker"},Row{2,17,0x38000,"shelf","private-room"},Row{9,0,0x1fffff,"shelf","locker"}}){
        Game g("me");boot(g);auto slot=ground(g,"c1",1);g.set(slot,2,100,100,20);
        auto out=g.tick();auto take=find(out,Op::Take);CHECK(take);if(!take)continue;
        g.core.reply(take->tag,200,okOf(cj("c1","porter","me",0,0,0,Crate,"",2)),g.now);
        g.rec(slot)->state=(g.rec(slot)->state&0xff)|(uint32_t(row.loc)<<8);
        g.rec(slot)->carrier=row.type;g.rec(slot)->carrierId=row.id;
        out=g.tick();auto put=find(out,Op::Put);
        CHECK(put&&put->where==row.where&&put->carrier==row.carrier&&put->fromWhere=="porter"&&put->fromHolder=="me");
        CHECK(!has(out,Action::Create)&&!has(out,Action::AddToPorter)&&!has(out,Action::Delete));
        if(!put)continue;
        auto c=json::parse(cj("c1",row.where,"me",0,0,0,Crate,"",3));c.set("carrier",row.carrier);
        g.core.reply(put->tag,200,okOf(c.dump()),g.now);
        out=g.tick();CHECK(out.requests.empty()&&out.actions.empty());
        // A load changes handles. Hello lists storage and keeps its place; no add or create is needed.
        for(auto& r:g.rs)r.slot+=0x10000;
        out=g.tick();auto hello=find(out,Op::Hello);CHECK(hello&&hello->held.size()==1);
        if(hello){CHECK(hello->held[0].where==row.where&&hello->held[0].carrier==row.carrier);
            auto wire=json::parse(body(*hello)).get("held").items();CHECK(wire.size()==1&&wire[0].get("where").string()==row.where&&wire[0].get("carrier").string()==row.carrier);
            g.core.reply(hello->tag,200,std::string("{\"format\":1,\"answers\":[{\"i\":0,\"do\":\"keep\",\"case\":")+c.dump()+"}]}",g.now);}
        out=g.tick();CHECK(out.actions.empty()&&out.requests.empty()&&g.core.mapped()==1);
        slot+=0x10000;g.set(slot,2,100,100,20);out=g.tick();take=find(out,Op::Take);
        CHECK(take&&take->fromWhere==row.where&&take->fromHolder=="me");
        // Another holder's storage has no copy, even for shelves; absence of a record never makes one.
        Game other("bob");boot(other);other.core.feed(200,feedOf({c.dump()}),other.now);out=other.tick();CHECK(out.actions.empty());
    }
    // Both hands use the Player carrier just as the back does. Unsupported carriers are never a take.
    for(uint8_t carrier:{uint8_t(1),uint8_t(8),uint8_t(16),uint8_t(18)}){
        Game g("me");boot(g);auto slot=ground(g,"c1",1);g.set(slot,2,0,0,0);g.rec(slot)->carrier=carrier;
        auto out=g.tick();CHECK(bool(find(out,Op::Take))==(carrier==1));}
}
// The core's log lines (Output::log): what it decided and why it did not act. Nothing here changes what it does.
// A porter with more carried and stored items than one hello may name (worn gear and full lockers are named too): the named
// case goes first, and the hello stays within what the server takes.
static void helloBounded(){
    Game g("me");for(unsigned i=0;i<HelloMax+20;++i)g.add(1000+i,0,2,100,100,20);
    g.core.feed(200,feedOf({cj("c1","porter","me",0,0,0)}),g.now);
    uint64_t s=g.add(Crate,7,2,100,100,20);
    auto o=g.tick();const Request* h=find(o,Op::Hello);CHECK(h&&h->held.size()==HelloMax&&h->held[0].hash!=Crate);
    if(h)g.core.reply(h->tag,200,noAnswers(),g.now);
    g.tick();CHECK(g.core.caseOf(s)=="c1");   // matched by its item once the hello is answered
    // A named item (a story unit) listed after them is still named.
    Game u("me");u.missions[M];for(unsigned i=0;i<HelloMax+20;++i)u.add(1000+i,0,2,100,100,20);
    unitRec(u,0,2,100,100,20);
    o=u.tick();h=find(o,Op::Hello);CHECK(h&&h->held.size()==HelloMax&&h->held[0].tag==uid(0));
}
static size_t logCount(const Game& g,const std::string& part){size_t n=0;for(auto& l:g.logs)if(l.find(part)!=std::string::npos)++n;return n;}
static void diagnostics(){
    // A hello answer is summarised by counts, not one line per item.
    Game g("me");g.missions[M];g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,mod::cargo::KindBody,2,0,0,0);
    unitRec(g,0,2,100,100,20);unitRec(g,1,2,100,100,20);
    auto o=g.tick();const Request* h=find(o,Op::Hello);CHECK(h);
    g.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+uj(0,"porter","me",0,0,0)+R"(},{"i":1,"do":"remove","case":)"+uj(1,"porter","bob",0,0,0)+"}]}",g.now);
    g.tick();CHECK(logCount(g,"hello applied: 2 carried items asked, keep 1, remove 1, adopt 0")==1);
    // A carried unit delivered because its order completed says so, with the unit.
    Game c("ann");c.missions[M];boot(c);unitRec(c,0,2,100,100,20);o=c.tick();c.core.reply(unitMake(o,0)->tag,200,okOf(uj(0,"porter","ann",0,0,0)),c.now);c.tick();
    c.rs.pop_back();c.missions.erase(M);c.completed.insert(M);c.tick();
    CHECK(logCount(c,"unit "+uid(0)+" delivered because its order")==1);
    // An arrived copy that is not made says why, once per unit and reason: far away, then (after one is made and lost) the cooldown.
    Game b("bob");b.missions[M].hasDestination=true;b.missions[M].destination={200,0,0};boot(b);
    b.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),b.now);b.run(30000);
    CHECK(logCount(b,"arrived copy not made: the porter is 200 m from the destination")==1);
    Game y("bob");y.missions[M];boot(y);y.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),y.now);y.run(30000);
    CHECK(logCount(y,"arrived copy not made: this game has no destination")==1);
    Game w("bob");w.missions[M].hasDestination=true;w.missions[M].destination={20,0,0};boot(w);w.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),w.now);
    w.tick();w.run(2000);w.rs.erase(w.rs.begin()+long(w.rs.size()-1));w.run(12000);
    CHECK(logCount(w,"arrived copy not made: one was made")==1);
    // Not under way here: nothing to explain.
    Game z("bob");boot(z);z.core.feed(200,feedOf({uj(1,"delivered","",3,0,0,"ann",9)}),z.now);z.run(3000);CHECK(logCount(z,"arrived copy")==0);
}
// ---- generated lost cargo: one case g<generator>.<round> for the whole group -------------------------------------------------
constexpr uint32_t GenUid=3037179189u,GenSeed=0xdcaa4139u,GenHash=0x4472f0e3u;
static const std::string GenId="g3037179189.3702145337";
// A record a generator made: kind 0 and no GUID, as live (2026-12-04); loc 1 lying, 2 carried.
static uint64_t genRec(Game& g,uint32_t hash,uint8_t loc,double x,double y,double z,uint32_t uid=GenUid,uint32_t round=GenSeed){
    uint64_t s=g.add(hash,0,loc,x,y,z);Record* r=g.rec(s);r->generator=uid;r->round=round;return s;}
static size_t deletes(const Game& g){size_t n=0;for(auto& a:g.actions)if(a.kind==Action::Delete&&a.id==GenId)++n;return n;}
static size_t makes(const std::vector<Request>& v){size_t n=0;for(auto& q:v)if(q.op==Op::Make)++n;return n;}
// A game that undoes the write of a copy's condition (live 2026-12-04: a created copy of a generated item went back to another value
// each time): the ledger's condition is written three times, never reported back as wear, and the writing stops with a line.
static void lifeUndone(){
    Game g("bob");boot(g);
    auto fj=cj("g3037179189.3702145337","ground","",3,0,0,GenHash);fj=fj.substr(0,fj.rfind(R"("life":[1,0.5]})"))+R"("life":[630,900]})";
    g.core.feed(200,feedOf({fj}),g.now);g.tick();g.tick();
    Record* r=g.hashed(GenHash,1);CHECK(r);if(!r)return;uint64_t slot=r->slot;
    size_t writes=0,reports=0;
    for(unsigned t=0;t<60000;t+=100){
        auto o=g.tick(100);
        for(auto& q:o.requests)if(q.op==Op::Life)++reports;
        Record* x=g.rec(slot);if(x){x->life[0]=0;x->life[1]=900;}   // the game puts it back
    }
    for(auto& a:g.actions)if(a.kind==Action::SetLife)++writes;
    CHECK(writes<=1&&reports==0&&logCount(g,"not written any more")==0);   // zero is the game's own value, not wear: nothing reported, nothing fought over
    // The ledger has 0 already (an older build reported it) and the game keeps putting the record back to 700: one write that sticks, then three that do not, then it is left.
    Game z("bob");boot(z);auto zj=cj("g3037179189.3702145337","ground","",3,0,0,GenHash);zj=zj.substr(0,zj.rfind(R"("life":[1,0.5]})"))+R"("life":[0,900]})";
    z.core.feed(200,feedOf({zj}),z.now);z.tick();z.tick();uint64_t zs=z.hashed(GenHash,1)->slot;
    for(unsigned t=0;t<60000;t+=100){z.tick(100);Record* x=z.rec(zs);if(x){x->life[0]=700;x->life[1]=900;}}
    size_t zw=0;for(auto& a:z.actions)if(a.kind==Action::SetLife)++zw;
    CHECK(zw==4&&logCount(z,"not written any more")==1);
    // A write that sticks resets the count: wear afterwards is still written back once to the ledger's value, and reported when lower.
    Game h("bob");boot(h);h.core.feed(200,feedOf({fj}),h.now);h.tick();h.tick();
    h.run(8000);Record* y=h.hashed(GenHash,1);CHECK(y&&y->life[0]==630);
    y->life[0]=500;auto reqs=h.collect(8000);CHECK(find(reqs,Op::Life));
}
static void worldCargo(){
    CHECK(generatedId(GenUid,GenSeed)==GenId&&generatedId(0,5).empty()&&generatedId(7,1)!=generatedId(7,2)&&generatedId(7,1)!=generatedId(8,1));
    // Untouched: never sent, never changed, in either game, however long it lies.
    Game a("ann");boot(a);genRec(a,GenHash,1,5,0,0);
    auto reqs=a.collect(8000);CHECK(reqs.empty()&&a.actions.empty()&&a.count(GenHash)==1);
    // Taken: the claim leaves in that tick, a make by id with no ref of the caller (idempotent by its id).
    uint64_t s=a.rs.back().slot;a.set(s,2,100,100,20);
    auto o=a.tick();const Request* m=find(o,Op::Make);
    CHECK(m&&m->id==GenId&&m->where=="porter"&&m->hash==GenHash&&o.requests.size()==1&&o.actions.empty());
    if(m){auto d=json::parse(body(*m));CHECK(d.get("id").string()==GenId&&!d.has("ref")&&!d.has("unit")&&d.get("where").string()=="porter");
        a.core.reply(m->tag,200,okOf(cj(GenId,"porter","ann",0,0,0,GenHash)),a.now);}
    reqs=a.collect(4000);CHECK(reqs.empty()&&a.actions.empty()&&a.core.caseOf(s)==GenId&&!a.core.mirror(s));
    // While the claim stands, the generator making the same round again (this game's old record freed, a new one with the same
    // generator and seed) is deleted, again each time.
    uint64_t again=genRec(a,GenHash,1,6,0,0);a.tick();
    CHECK(deletes(a)==1&&!a.hashed(GenHash,1)&&a.core.caseOf(again).empty());
    genRec(a,GenHash,1,6,0,0);a.tick();CHECK(deletes(a)==2&&!a.hashed(GenHash,1));
    CHECK(a.hashed(GenHash,2)&&a.core.caseOf(s)==GenId);   // his own carried record is never touched
    // The next round (the generator drew again: another seed) is untouched again.
    genRec(a,GenHash,1,6,0,0,GenUid,GenSeed+1);a.run(3000);CHECK(deletes(a)==2&&a.hashed(GenHash,1)&&a.collect(3000).empty());
    // He sets it down: the case lies there; another game's untouched copy goes and the ledger's one is shown.
    a.set(s,1,3,0,0);
    reqs=a.collect(3000);const Request* p=find(reqs,Op::Put);CHECK(p&&p->id==GenId&&p->where=="ground");

    // Bob's game has its own untouched copy of the same round, far from him. Ann has taken it: nothing is said to a porter who cannot
    // see it, the copy goes; the generator making it again is deleted again; the round after is left.
    Game b("bob");boot(b);
    uint64_t far=genRec(b,GenHash,1,500,0,0);b.tick();CHECK(b.actions.empty());   // no case yet
    b.core.feed(200,feedOf({cj(GenId,"porter","ann",0,0,0,GenHash)}),b.now);o=b.tick();
    CHECK(countOf(o,Action::Delete)==1&&!b.hashed(GenHash,1)&&b.notices.empty()&&b.core.caseOf(far).empty()&&countOf(o,Op::Make)==0);
    genRec(b,GenHash,1,500,0,0);b.tick();CHECK(deletes(b)==2&&!b.hashed(GenHash,1));
    genRec(b,GenHash,1,500,0,0);b.tick();CHECK(deletes(b)==3);
    genRec(b,GenHash,1,500,0,0,GenUid,GenSeed+1);b.run(3000);CHECK(deletes(b)==3&&b.hashed(GenHash,1));
    CHECK(logCount(b,"world cargo "+GenId+" copy deleted")==3);
    // A copy beside him is told once: "ann already has it".
    Game n("bob");boot(n);n.core.feed(200,feedOf({cj(GenId,"porter","ann",0,0,0,GenHash)}),n.now);
    genRec(n,GenHash,1,3,0,0);n.tick();genRec(n,GenHash,1,3,0,0);n.tick();CHECK(n.notices==std::vector<std::string>{"ann already has it"}&&deletes(n)==2);
    // A game that is not told yet takes its own copy: the claim answers with Ann's case, the copy goes and he is told.
    Game c("cee");boot(c);uint64_t cs=genRec(c,GenHash,1,4,0,0);c.set(cs,2,100,100,20);o=c.tick();m=find(o,Op::Make);CHECK(m&&m->id==GenId);
    if(m)c.core.reply(m->tag,200,existingOf(cj(GenId,"porter","ann",0,0,0,GenHash)),c.now);
    o=c.tick();CHECK(countOf(o,Action::Delete)==1&&!c.hashed(GenHash)&&c.notices==std::vector<std::string>{"ann already has it"});
    // The claim answered by the case he holds already (a repeated make): kept.
    Game k("ann");boot(k);uint64_t ks=genRec(k,GenHash,1,4,0,0);k.set(ks,2,100,100,20);o=k.tick();m=find(o,Op::Make);
    if(m)k.core.reply(m->tag,200,existingOf(cj(GenId,"porter","ann",0,0,0,GenHash)),k.now);
    k.run(2000);CHECK(k.hashed(GenHash,2)&&k.core.caseOf(ks)==GenId);
    // A claim the server did not answer is made again; a refusal keeps the record his own.
    Game t("ann");boot(t);uint64_t ts=genRec(t,GenHash,1,4,0,0);t.set(ts,2,100,100,20);o=t.tick();m=find(o,Op::Make);
    if(m)t.core.reply(m->tag,0,"",t.now);
    reqs=t.collect(5000);CHECK(makes(reqs)>=1&&t.hashed(GenHash,2));
    // The case lies on the ground elsewhere (set down by Ann): his untouched copy goes; one lying where the ledger has it is the case.
    Game g1("bob");boot(g1);g1.core.feed(200,feedOf({cj(GenId,"ground","",40,0,0,GenHash)}),g1.now);
    uint64_t other=genRec(g1,GenHash,1,500,0,0);o=g1.tick();CHECK(!g1.rec(other)&&countOf(o,Action::Create)==1);
    g1.tick();
    Game g2("bob");boot(g2);g2.core.feed(200,feedOf({cj(GenId,"ground","",40,0,0,GenHash)}),g2.now);
    uint64_t here=genRec(g2,GenHash,1,40,0,0);o=g2.tick();CHECK(g2.rec(here)&&g2.core.caseOf(here)==GenId&&countOf(o,Action::Delete)==0&&countOf(o,Action::Create)==0);
    // Taken from the ground by Bob, who is not the holder: after Ann put it down the take is the ordinary one (a take, not a make).
    g2.porter={40,0,0};g2.set(here,2,100,100,20);reqs=g2.collect(1000);const Request* tk=find(reqs,Op::Take);CHECK(tk&&tk->id==GenId&&makes(reqs)==0);
    // A world item sitting in a MULE post is untouched until a porter takes it: not claimed while it lies there, and
    // claimed like any take once it reaches his back.
    Game pt("ann");boot(pt);uint64_t ps=genRec(pt,GenHash,2,40,0,0);
    pt.rec(ps)->carrier=mod::worldpost::CarrierMulePost;pt.rec(ps)->carrierId=0x123;
    pt.rec(ps)->postConstruction=4242;pt.rec(ps)->postSlot=mod::worldpost::SlotPrivate;
    o=pt.tick();CHECK(countOf(o,Op::Make)==0&&pt.core.caseOf(ps).empty());
    pt.set(ps,2,100,100,20);reqs=pt.collect(1000);const Request* pm=find(reqs,Op::Make);CHECK(pm&&pm->id==GenId);
    // Delivered, used up, lost: every game's copy of that round stays out.
    for(const char* where:{"delivered","gone","lost"}){
        Game d("bob");boot(d);d.core.feed(200,feedOf({cj(GenId,where,"",0,0,0,GenHash)}),d.now);
        genRec(d,GenHash,1,500,0,0);o=d.tick();CHECK(countOf(o,Action::Delete)==1&&!d.hashed(GenHash)&&countOf(o,Op::Make)==0);}
    // The cargo menu stages a pick-up on the Ground carrier: not taken yet, nothing claimed; it is when it settles on his back.
    Game st("ann");boot(st);uint64_t ss=genRec(st,GenHash,1,4,0,0);st.set(ss,2,100,100,20);st.rec(ss)->carrier=mod::cargo::CarrierGround;
    reqs=st.collect(2000);CHECK(makes(reqs)==0);st.rec(ss)->carrier=mod::cargo::CarrierPlayer;reqs=st.collect(1000);CHECK(makes(reqs)==1);
    // A load: his carried item is named to the ledger by its generator; the answer keeps it.
    Game l("ann");l.add(1,0,1,0,0,0);genRec(l,GenHash,2,100,100,20);o=l.tick();const Request* h=find(o,Op::Hello);
    CHECK(h&&h->held.size()==1&&h->held[0].tag==GenId&&h->held[0].hash==GenHash);
    if(h)l.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"keep","case":)"+cj(GenId,"porter","ann",0,0,0,GenHash)+"}]}",l.now);
    reqs=l.collect(3000);CHECK(makes(reqs)==0&&l.core.caseOf(l.hashed(GenHash,2)->slot)==GenId);
    // ...and removed when another has it.
    Game l2("bob");l2.add(1,0,1,0,0,0);genRec(l2,GenHash,2,100,100,20);o=l2.tick();h=find(o,Op::Hello);
    if(h)l2.core.reply(h->tag,200,R"({"format":1,"answers":[{"i":0,"do":"remove","case":)"+cj(GenId,"porter","ann",0,0,0,GenHash)+"}]}",l2.now);
    l2.tick();CHECK(!l2.hashed(GenHash));
    // The ledger has the case with this porter and no record of his is mapped to it (his own is not seen yet): an untouched record of the
    // round is the generator making it again, not his item.
    Game rg("ann");boot(rg);rg.core.feed(200,feedOf({cj(GenId,"porter","ann",0,0,0,GenHash)}),rg.now);
    uint64_t regen=genRec(rg,GenHash,1,6,0,0);o=rg.tick();CHECK(countOf(o,Action::Delete)==1&&!rg.rec(regen)&&rg.core.caseOf(regen).empty());
    // The kill switch: nothing of generated cargo is shared, whatever the ledger holds.
    Config off;off.worldCargo=false;Game z("bob",off);boot(z);z.core.feed(200,feedOf({cj(GenId,"porter","ann",0,0,0,GenHash)}),z.now);
    uint64_t zs=genRec(z,GenHash,1,5,0,0);z.set(zs,2,100,100,20);reqs=z.collect(5000);CHECK(reqs.empty()&&z.actions.empty()&&z.hashed(GenHash,2));
    // The server's world_cargo rule off covers MULE loot as well: an m case that is still in the feed is never drawn here.
    {const std::string mid="m0123456789abcdef0123456789abcdef.0";auto theFeed=[&](bool worldOn){auto f=feedOf({cj(mid,"ground","",1,0,0,Other)});
        if(!worldOn){f.replace(f.find("\"on\":true")+9,0,",\"world_on\":false");}return f;};
     Game mo("bob");boot(mo);mo.core.feed(200,theFeed(false),mo.now);mo.tick();mo.tick();CHECK(!mo.hashed(Other));
     Game mn("bob");boot(mn);mn.core.feed(200,theFeed(true),mn.now);mn.tick();mn.tick();CHECK(mn.hashed(Other));}
    // Order cargo is never generated cargo, and a record no generator made keeps today's rules (his own until set down).
    Game u("ann");u.missions[M];boot(u);uint64_t us=unitRec(u,0,2,100,100,20);u.rec(us)->generator=GenUid;u.rec(us)->round=GenSeed;o=u.tick();
    CHECK(countOf(o,Op::Make)==1&&find(o,Op::Make)->id==uid(0));
}
// Make refs: each game process starts at its own base, so a new run's first crate never reuses a ref the server holds.
static void makeRefs(){
    for(uint64_t base:{uint64_t(1),uint64_t(1796277000000000)}){
        Config c;c.refBase=base;Game g("me",c);g.add(Crate,7,2,100,100,20);g.porter={0,0,0};boot(g,false);
        uint64_t s=g.rs[0].slot;g.set(s,1,100,100,20);g.run(2000);g.collect(4000);g.set(s,1,3,0,0);g.collect(600);
        auto reqs=g.collect(1000);const Request* m=find(reqs,Op::Make);CHECK(m&&m->ref==base);}
}
static void mapCargo(){
    const std::string id="w00112233445566778899aabbccddeeff";mod::worldcargo::Guid guid{};CHECK(mod::worldcargo::guid(id,guid));
    Game a("ann");boot(a);auto slot=a.add(Crate,0,1,5,0,0);a.rec(slot)->origin=guid;
    CHECK(a.collect(2000).empty());a.set(slot,2,100,100,20);auto o=a.tick();const auto* q=find(o,Op::Make);CHECK(q&&q->id==id&&q->where=="porter");
    if(q)a.core.reply(q->tag,200,okOf(cj(id,"porter","ann",0,0,0)),a.now);
    a.tick();CHECK(a.core.caseOf(slot)==id);
    a.set(slot,1,3,0,0);auto requests=a.collect(3000);CHECK(find(requests,Op::Put)&&find(requests,Op::Put)->id==id);
    Game b("bob");boot(b);b.core.feed(200,feedOf({cj(id,"porter","ann",0,0,0)}),b.now);
    auto other=b.add(Crate,0,1,500,0,0);b.rec(other)->origin=guid;o=b.tick();CHECK(countOf(o,Action::Delete)==1&&!b.rec(other));
    other=b.add(Crate,0,1,500,0,0);b.rec(other)->origin=guid;b.tick();CHECK(!b.rec(other));
    Game c("bob");boot(c);const auto copy=ground(c,id,3);c.tick();CHECK(c.rec(copy)&&c.rec(copy)->origin==guid);o=c.tick();CHECK(countOf(o,Action::Tag)==0&&countOf(o,Action::Delete)==0);
    c.world++;o=c.tick();q=find(o,Op::Hello);CHECK(q); // a ground case is recovered by its GUID after the load, without hash matching
    if(q)c.core.reply(q->tag,200,noAnswers(),c.now);
    o=c.tick();CHECK(c.core.caseOf(copy)==id&&countOf(o,Action::Create)==0);
    Game retired("bob");boot(retired);Feed f;f.read=true;f.worldSetKnown=true;f.worldSet.insert(id);retired.core.feed(f,retired.now);
    other=retired.add(Crate,0,1,500,0,0);retired.rec(other)->origin=guid;o=retired.tick();CHECK(countOf(o,Action::Delete)==1);
    // A partial full feed keeps the old claimed set and ground mappings until the final page.
    Feed first;first.read=true;first.worldSetKnown=true;first.full=true;first.more=true;c.core.feed(first,c.now);o=c.tick();CHECK(c.rec(copy)&&countOf(o,Action::Delete)==0);
    auto final=parseFeed(feedOf({cj(id,"ground","",3,0,0)}));final.worldSetKnown=true;final.worldSet.insert(id);c.core.feed(final,c.now);c.tick();CHECK(c.rec(copy));
    Config off;off.worldCargo=false;Game z("bob",off);boot(z);slot=z.add(Crate,0,2,100,100,20);z.rec(slot)->origin=guid;CHECK(z.collect(3000).empty());
}

// Two fake games, one fake MULE, the actual server store: different local rolls, first take wins, stream/re-init stays empty.
static void muleFix(){
    const std::string uuid="0123456789abcdef0123456789abcdef",id="m"+uuid+".0";
    world::cases::Store server;Game a("ann"),b("bob");boot(a);boot(b);
    auto feed=[&](Game& g){g.core.feed(200,server.read(g.me,0,226,0,0,3000,int64_t(g.now/1000)).dump(),g.now);};
    feed(a);feed(b);
    auto spawn=[&](Game& g,uint32_t hash,bool authority){auto h=g.add(hash,0,2,1,0,0);auto r=g.rec(h);r->type=4;r->mule=uuid;r->muleAuthority=authority;r->carrier=8;r->carrierId=42;r->amount=125.5f;return h;};
    auto x=spawn(a,Crate,true),y=spawn(b,Other,false);
    auto o=b.tick();CHECK(o.requests.empty()&&!has(o,Action::ReplaceMule)&&b.rec(y));
    o=a.tick();auto q=find(o,Op::Fix);CHECK(q&&q->id==id&&q->hash==Crate&&q->amount==125.5f&&!find(o,Op::Make));
    if(!q)return;
    auto d=json::parse(body(*q));CHECK(d.get("op").string()=="fix"&&d.get("item").integer()==Crate&&d.get("amount").real()==125.5&&!d.has("ref"));
    auto ans=server.say(a.me,d,int64_t(a.now/1000));CHECK(ans.status==200&&!server.find(id));
    CHECK(!find(a.tick(),Op::Fix));a.core.reply(q->tag,ans.status,ans.body.dump(),a.now);
    CHECK(!find(a.tick(),Op::Fix)&&!has(a.tick(),Action::ReplaceMule)&&a.rec(x));
    feed(b);o=b.tick();auto replace=act(o.actions,Action::ReplaceMule);
    CHECK(replace&&replace->hash==Crate&&replace->slot==y&&replace->carrierId==42&&replace->amount==125.5f&&!b.rec(y));
    CHECK(b.count(Crate)==1&&!find(o,Op::Make)&&!find(o,Op::Fix));
    o=b.tick();CHECK(!has(o,Action::ReplaceMule)&&!find(o,Op::Fix));
    // A racing authority gets the first writer's choice from a 409, before another feed arrives.
    Game race("race");boot(race);Feed known;known.read=true;race.core.feed(known,race.now);auto z=spawn(race,Other,true);
    o=race.tick();q=find(o,Op::Fix);CHECK(q);if(q){ans=server.say(race.me,json::parse(body(*q)),int64_t(race.now/1000));CHECK(ans.status==409);
        race.core.reply(q->tag,ans.status,ans.body.dump(),race.now);o=race.tick();CHECK(has(o,Action::ReplaceMule)&&!race.rec(z)&&race.count(Crate)==1);}
    // A network failure retries, and a newly assigned authority reports without waiting for a new cargo record.
    Game retry("retry");boot(retry);retry.core.feed(known,retry.now);z=spawn(retry,Other,false);CHECK(!find(retry.tick(),Op::Fix));
    retry.rec(z)->muleAuthority=true;o=retry.tick();q=find(o,Op::Fix);CHECK(q);if(q){retry.core.reply(q->tag,0,"",retry.now);
        CHECK(!find(retry.tick(),Op::Fix));CHECK(find(retry.tick(3001),Op::Fix));}
    // Claimed rounds are deleted, never fixed or replaced, even when the case is outside the feed's radius.
    auto claim=json::parse(R"({"op":"make","hash":77,"item":0,"amount":125.5,"life":[1,1],"where":"porter","x":0,"y":0,"z":0,"area":226})");claim.set("id",id);
    CHECK(server.say("ann",claim,int64_t(a.now/1000)).status==200);feed(b);o=b.tick();CHECK(b.count(Crate)==0&&!find(o,Op::Fix)&&!has(o,Action::ReplaceMule));
    y=spawn(b,Other,true);o=b.tick();CHECK(!b.rec(y)&&!find(o,Op::Fix)&&!has(o,Action::ReplaceMule));
    // Metadata advancing the round alone wins over even a stale fix for the spent round.
    Game spent("spent");boot(spent);known.mules={{uuid,1,30000,Crate,125.5f}};spent.core.feed(known,spent.now);z=spawn(spent,Other,true);
    o=spent.tick();CHECK(!spent.rec(z)&&!find(o,Op::Fix)&&!has(o,Action::ReplaceMule));
    // A failed/stub adapter keeps the record and retries at a bounded rate; same hash and detached loot stay alone.
    Game stub("stub");boot(stub);known.mules={{uuid,0,0,Crate,125.5f}};stub.core.feed(known,stub.now);z=spawn(stub,Other,false);stub.applyActions=false;
    CHECK(has(stub.tick(),Action::ReplaceMule)&&stub.rec(z));CHECK(!has(stub.tick(),Action::ReplaceMule));CHECK(has(stub.tick(3001),Action::ReplaceMule));
    stub.rec(z)->hash=Crate;CHECK(!has(stub.tick(),Action::ReplaceMule));stub.rec(z)->hash=Other;stub.rec(z)->state=1u<<8;
    o=stub.tick(3001);CHECK(!has(o,Action::ReplaceMule)&&!find(o,Op::Fix));
    Config off;off.worldCargo=false;Game disabled("off",off);boot(disabled);disabled.core.feed(known,disabled.now);spawn(disabled,Other,true);o=disabled.tick();
    CHECK(!find(o,Op::Fix)&&!has(o,Action::ReplaceMule));
}
// One item per MULE round: only the single carried category 4 record is reported or replaced, once.
static void muleFixOne(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    Feed known;known.read=true;known.mules={{uuid,0,0,Crate,125.5f}};
    auto spawn=[&](Game& g,uint32_t hash,uint8_t type){auto h=g.add(hash,0,2,1,0,0);auto r=g.rec(h);r->type=type;r->mule=uuid;r->carrier=8;r->carrierId=42;r->amount=1;return h;};
    auto logged=[&](Game& g,const std::string& what){unsigned n=0;for(auto& l:g.logs)if(l.find(what)!=std::string::npos)++n;return n;};
    {Game g("bob");boot(g);g.core.feed(known,g.now);auto four=spawn(g,Other,4),five=spawn(g,Other,5),sixteen=spawn(g,Other,16);
     g.rec(sixteen)->state=1u<<8;
     auto o=g.tick();size_t n=0;for(auto& a:o.actions)if(a.kind==Action::ReplaceMule){++n;CHECK(a.slot==four&&a.type==4);}
     CHECK(n==1&&g.rec(five)&&g.rec(sixteen)&&!g.rec(four)&&g.count(Crate)==1);
     o=g.tick();CHECK(!has(o,Action::ReplaceMule)&&g.rec(five)&&g.count(Crate)==1);
     o=g.tick(3001);CHECK(!has(o,Action::ReplaceMule));}
    // An authority with a category 5 record only reports nothing; with both it reports the category 4 hash.
    {Game g("ann");boot(g);Feed open;open.read=true;g.core.feed(open,g.now);auto five=spawn(g,Other,5);g.rec(five)->muleAuthority=true;
     CHECK(!find(g.tick(),Op::Fix));auto four=spawn(g,Crate,4);g.rec(four)->muleAuthority=true;auto q=find(g.tick(),Op::Fix);CHECK(q&&q->hash==Crate);}
    // Two carried category 4 records: left alone, noted once.
    {Game g("bob");boot(g);g.core.feed(known,g.now);auto a=spawn(g,Other,4),b=spawn(g,Other+1,4);
     CHECK(!has(g.tick(),Action::ReplaceMule)&&!has(g.tick(3001),Action::ReplaceMule)&&g.rec(a)&&g.rec(b)&&logged(g,"fix skipped")==1);}
    // The game rolls again after the replacement: not replaced in a loop, noted once.
    {Game g("bob");boot(g);g.core.feed(known,g.now);spawn(g,Other,4);
     CHECK(has(g.tick(),Action::ReplaceMule)&&g.count(Crate)==1);
     auto* again=g.hashed(Crate,2);CHECK(again);if(again)again->hash=Other+2;
     CHECK(!has(g.tick(3001),Action::ReplaceMule)&&!has(g.tick(3001),Action::ReplaceMule)&&logged(g,"rolled again")==1&&g.count(Other+2)==1);}
}
static void muleCargo(){
    const std::string uuid="0123456789abcdef0123456789abcdef",id="m"+uuid+".0";
    world::cases::Store server;Game a("ann"),b("bob");boot(a);boot(b);a.core.feed(200,feedOf({}),a.now);b.core.feed(200,feedOf({}),b.now);
    auto spawn=[&](Game& g,uint32_t hash){auto h=g.add(hash,0,2,1,0,0);auto r=g.rec(h);r->type=4;r->mule=uuid;r->muleAuthority=g.me=="ann";r->carrier=8;return h;};
    auto x=spawn(a,Crate),y=spawn(b,Other);CHECK(!find(a.tick(),Op::Make)&&!find(b.tick(),Op::Make));
    auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,int64_t(a.now/1000),true};};
    auto pump=[&](Game& g,unsigned dt=100){auto o=g.tick(dt);for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup,0,1);g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}return o;};
    auto feed=[&](Game& g){g.core.feed(200,server.read(g.me,0,226,0,0,3000,int64_t(g.now/1000),lookup,0).dump(),g.now);};
    a.set(x,1,1,0,0);pump(a);a.set(x,2,100,100,20);auto o=pump(a);CHECK(find(o,Op::Make)&&find(o,Op::Make)->id==id);
    CHECK(server.find(id)&&server.find(id)->holder=="ann");feed(b);pump(b);CHECK(!b.rec(y));
    y=spawn(b,Other);pump(b);CHECK(!b.rec(y)); // new init before restock
    // After restock a fresh roll has the next id and remains untouched. Old copies are still gone.
    a.now+=61000;b.now=a.now;feed(b);y=spawn(b,Other);pump(b);CHECK(b.rec(y)&&!find(b.tick(),Op::Make));
    b.set(y,2,100,100,20);o=pump(b);CHECK(find(o,Op::Make)&&find(o,Op::Make)->id=="m"+uuid+".1");
    // A case stolen from A goes to mule, hidden in B, then the authority lands it on the ground for both games.
    auto r=a.rec(x);CHECK(r);if(!r)return;r->carrier=8;r->mule=uuid;r->muleAuthority=true;r->position={1,0,0};
    o=pump(a);CHECK(find(o,Op::Put)&&find(o,Op::Put)->where=="mule");
    CHECK(server.find(id)&&server.find(id)->where=="mule"&&server.find(id)->holder==uuid);
    feed(b);pump(b);CHECK(!b.hashed(Crate));
    a.set(x,1,2,0,0);o=pump(a);CHECK(find(o,Op::Put)&&find(o,Op::Put)->where=="ground");
    feed(a);feed(b);for(int k=0;k<20;++k){pump(a);pump(b);}CHECK(a.count(Crate)==1&&b.count(Crate)==1);
    // Shelves are also a landing, never a porter take from carrier 8.
    r=a.rec(x);if(!r)return;r->state=2u<<8;r->carrier=8;r->mule=uuid;r->muleAuthority=true;
    // The shelf test starts with the ledger's mule state directly.
    Game shelf("ann");boot(shelf);auto h=spawn(shelf,123);shelf.rec(h)->type=0;
    shelf.core.feed(200,feedOf({cj("cstolen","mule",uuid,1,0,0,123)}),shelf.now);shelf.tick();
    shelf.rec(h)->carrier=9;o=shelf.tick();CHECK(find(o,Op::Put)&&find(o,Op::Put)->where=="shelf");
    // A late game can know only the round metadata (case outside this feed page/radius or already pruned).
    Game late("late");boot(late);Feed rounds;rounds.read=true;rounds.full=true;rounds.mules.push_back({uuid,2,30000});late.core.feed(rounds,late.now);
    auto lateSlot=spawn(late,Other);late.tick();CHECK(!late.rec(lateSlot));
    late.now+=31000;rounds.mules[0].waitMs=0;late.core.feed(rounds,late.now);lateSlot=spawn(late,Other);late.tick();CHECK(late.rec(lateSlot));
    // The kill switch never claims MULE loot.
    Config off;off.worldCargo=false;Game solo("solo",off);boot(solo);auto z=spawn(solo,99);solo.set(z,2,0,0,0);CHECK(!find(solo.tick(),Op::Make));
}
// A MULE gathers a mapped ground case: the game whose MULE took it reports custody at once, whichever game runs that MULE now (the camp
// may have changed hands since the theft: the new runner's MULE never had it), and no copy is deleted on the way.
static void muleGround(){
    const std::string uuid="0123456789abcdef0123456789abcdef",id="m"+uuid+".1";
    // The game that runs the MULE, its porter the nearest to the case, says so at once; one that does not run it (the camp changed
    // hands since) only when the server still says `ground` 120 s after its MULE took it; one whose porter is farther from the case
    // than another's (the far game's MULE runs there too: live mf1, mf4) never.
    for(int k=0;k<3;++k){
        const bool authority=k!=1,farther=k==2;
        Game g("ann");boot(g);auto slot=ground(g,id,5);
        CHECK(g.core.caseOf(slot)==id);
        if(farther){g.porter={200,0,0};g.others={{150,0,0}};}
        g.set(slot,2,7,2,3);auto r=g.rec(slot);r->carrier=8;r->mule=uuid;r->muleAuthority=authority;
        auto o=g.tick();const Request* put=find(o,Op::Put);
        CHECK(!has(o,Action::Delete)&&g.rec(slot)&&g.core.caseOf(slot)==id);
        if(authority&&!farther){
            CHECK(put&&put->id==id&&put->where=="mule"&&put->carrier==uuid&&put->at==std::array<double,3>{7,2,3}&&put->area==g.area);
            CHECK(put&&put->fromWhere=="ground"&&put->fromHolder.empty());
            continue;}
        CHECK(!put);
        auto early=g.collect(118000,1000);CHECK(!find(early,Op::Put)&&g.rec(slot)&&g.core.caseOf(slot)==id);
        auto later=g.collect(farther?600000:3000,1000);const Request* p=find(later,Op::Put);
        if(farther){CHECK(!p&&!has(g.tick(),Action::Delete)&&g.rec(slot)&&g.core.caseOf(slot)==id);continue;}   // never: its world alone saw it
        CHECK(p&&p->id==id&&p->where=="mule"&&p->carrier==uuid&&p->fromWhere=="ground");
    }
    // Its MULE drops it where the server refuses the landing (far): the record stays while the landing is asked again (live mf2).
    {Game g("ann");boot(g);auto slot=ground(g,id,5);g.set(slot,2,7,2,3);auto r=g.rec(slot);r->carrier=8;r->mule=uuid;r->muleAuthority=true;
     auto o=g.tick();const Request* put=find(o,Op::Put);CHECK(put&&put->where=="mule");
     if(put)g.core.reply(put->tag,200,R"({"format":1,"case":)"+cj(id,"mule",uuid,7,2,3)+"}",g.now);
     g.set(slot,1,180,0,0);r=g.rec(slot);r->mule=uuid;r->muleAuthority=true;
     o=g.tick();put=find(o,Op::Put);CHECK(put&&put->where=="ground");
     if(put)g.core.reply(put->tag,403,R"({"format":1,"code":"far","case":)"+cj(id,"mule",uuid,7,2,3)+"}",g.now);
     bool deleted=false,again=false;for(int k=0;k<600;++k){auto t=g.tick(100);deleted=deleted||has(t,Action::Delete);if(auto p=find(t,Op::Put))again=again||p->where=="ground";}
     CHECK(!deleted&&g.rec(slot)&&g.core.caseOf(slot)==id&&again);}
    // A farther game whose own MULE copy lands it (in the post, on the ground) waits while the nearer game's MULE has it (live mf3).
    {Game g("ann");boot(g);g.porter={200,0,0};g.others={{150,0,0}};
     const std::string onMule=R"({"format":1,"case":)"+cj("cfar","mule",uuid,0,0,0)+"}";
     // Every request answered as the server would while the MULE has it (a follow is taken; a landing is not asked yet).
     auto run=[&](unsigned ms){std::vector<Request> all;for(unsigned t=0;t<ms;t+=1000){auto o=g.tick(1000);for(auto& q:o.requests){all.push_back(q);g.core.reply(q.tag,200,onMule,g.now);}}return all;};
     g.core.feed(200,feedOf({cj("cfar","mule",uuid,0,0,0)}),g.now);g.tick();
     auto h=g.add(Crate,0,1,20,0,0);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;r->state=2u<<8;run(3000);
     CHECK(g.core.caseOf(h)=="cfar");
     r=g.rec(h);if(r){r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;r->position={20,0,0};}
     bool landed=false;for(auto& q:run(470000))landed=landed||(q.op==Op::Put&&q.where=="post");
     CHECK(!landed&&g.rec(h)&&g.core.caseOf(h)=="cfar");
     for(auto& q:run(20000))landed=landed||(q.op==Op::Put&&q.where=="post"&&q.carrier=="post-4242-19");
     CHECK(landed);}
    // A MULE that takes it out of a post again is still reported only by the game that runs it.
    {Game g("ann");boot(g);g.core.feed(200,feedOf({R"({"id":"cpost","hash":)"+std::to_string(Crate)+R"(,"where":"post","holder":"","carrier":"post-4242-19","x":140,"y":0,"z":0,"area":226,"changed":1,"life":[1,0.5]})"}),g.now);
     auto h=g.add(Crate,0,2,140,0,0);auto r=g.rec(h);r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;g.porter={130,0,0};
     g.tick();g.tick();CHECK(g.core.caseOf(h)=="cpost");r=g.rec(h);if(!r)return;r->carrier=8;r->mule=uuid;r->muleAuthority=false;
     auto reqs=g.collect(2000);CHECK(!find(reqs,Op::Put));}
}
// A stolen case that lands in a MULE post is in the place `post`: its carrier is the construction id and slot kind (worldpost.h),
// never the local carrier id. Without a known construction it is a shelf with the existing storage text.
static void postCarrier(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    auto stolen=[&](Game& g){
        // A porter's case the MULE stole: type 0, so it is matched by its item (a MULE roll would get an `m` id).
        auto h=g.add(Crate,0,2,1,0,0);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;
        g.core.feed(200,feedOf({cj("cstolen","mule",uuid,1,0,0,Crate)}),g.now);g.tick();
        return r;};
    Game g("ann");boot(g);auto r=stolen(g);
    r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPublic;
    auto o=g.tick();const Request* put=find(o,Op::Put);
    CHECK(put&&put->where=="post"&&put->carrier=="post-4242-20");
    CHECK(put&&put->carrier!="locker"&&put->carrier!=std::to_string(r->carrierId));
    // A terminal shelf (no construction known) says `locker`, as before.
    Game k("ann");boot(k);auto r2=stolen(k);
    r2->carrier=9;r2->carrierId=mod::worldpost::CarrierIdNone;
    auto o2=k.tick();const Request* p2=find(o2,Op::Put);
    CHECK(p2&&p2->where=="shelf"&&p2->carrier=="locker");
}
// A MULE's delivery to its post, with the server: the authority reports `post`, every game near it shows the case there (a copy
// made at the post), any porter who takes it there has it, and the game whose post held it lets its record go.
static void mulePost(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    world::cases::Store server;Game a("ann"),b("bob");a.porter={0,0,0};b.porter={300,0,0};boot(a);boot(b);
    std::map<std::string,std::array<double,3>> at{{"ann",{0,0,0}},{"bob",{300,0,0}}};
    auto lookup=[&](const std::string& who,const std::string&,const std::string&){auto p=at[who];return world::cases::Place{p[0],p[1],p[2],0,226,int64_t(a.now/1000),true};};
    auto pump=[&](Game& g,unsigned dt=100){auto o=g.tick(dt);for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup,0,1);g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}return o;};
    auto feed=[&](Game& g){g.core.feed(200,server.read(g.me,0,226,g.porter[0],g.porter[2],3000,int64_t(g.now/1000),lookup,0).dump(),g.now);};
    auto made=server.say("ann",json::parse(R"({"op":"make","ref":1,"hash":77,"item":0,"life":[1,0.5],"where":"ground","x":5,"y":0,"z":0,"area":226})"),int64_t(a.now/1000),lookup,0,1);
    CHECK(made.status==200);const std::string id=made.body.get("case").get("id").string();
    feed(a);a.tick();a.tick();auto x=a.core.caseOf(a.hashed(Crate,1)?a.hashed(Crate,1)->slot:0)==id?a.hashed(Crate,1)->slot:0;CHECK(x);if(!x)return;
    // The MULE gathers it (ann's game runs it), walks home and puts it in its post 120 m on.
    auto r=a.rec(x);r->state=2u<<8;r->carrier=8;r->mule=uuid;r->muleAuthority=true;r->position={20,0,0};
    for(int k=0;k<5;++k){pump(a);}
    CHECK(server.find(id)&&server.find(id)->where=="mule");
    at["ann"]={-400,0,0};a.porter={-400,0,0};   // ann walked on: the landing is checked against the MULE's camp
    r=a.rec(x);r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;r->position={140,0,0};
    auto o=pump(a);const Request* put=find(o,Op::Put);
    CHECK(put&&put->where=="post"&&put->carrier=="post-4242-19");
    auto c=server.find(id);CHECK(c&&c->where=="post"&&c->holder.empty()&&c->carrier=="post-4242-19");
    // The game whose post holds it keeps its record there: no delete, no take, no new report.
    feed(a);for(int k=0;k<20;++k){o=pump(a);CHECK(!has(o,Action::Delete)&&!find(o,Op::Take)&&!find(o,Op::Put));}
    CHECK(a.rec(x)&&a.core.caseOf(x)==id);
    // Bob's game never saw the MULE: it makes its copy where the post stands, named for the post, and reports nothing while it lies.
    feed(b);o=pump(b);auto mk=act(o.actions,Action::Create);
    CHECK(mk&&mk->id==id&&mk->post=="post-4242-19"&&mk->at==std::array<double,3>{140,0,0});
    for(int k=0;k<20;++k){o=pump(b);CHECK(!find(o,Op::Take)&&!has(o,Action::Delete));}
    auto y=b.hashed(Crate,1);CHECK(y&&b.core.caseOf(y->slot)==id&&b.count(Crate)==1&&act(b.actions,Action::IntoPost));if(!y)return;
    CHECK(act(b.actions,Action::IntoPost)->slot==y->slot&&act(b.actions,Action::IntoPost)->post=="post-4242-19");   // asked once; the game here could not
    // A copy that fell off the post's shelf is still that case's (made at 140, lying 3 m below): no second copy is made.
    {Game f("bob");f.porter={150,0,0};boot(f);f.core.feed(200,feedOf({R"({"id":"cfell","hash":77,"where":"post","holder":"","carrier":"post-4242-19","x":140,"y":0,"z":0,"area":226,"changed":1,"amount":50,"life":[1,0.5]})"}),f.now);
     auto o=f.tick();CHECK(countOf(o,Action::Create)==1);f.rs.back().position={140,-3,0};
     size_t amounts=0;for(int k=0;k<200;++k){o=f.tick();CHECK(countOf(o,Action::Create)==0);amounts+=countOf(o,Action::SetAmount);}
     CHECK(f.count(Crate)==1&&f.core.caseOf(f.rs.back().slot)=="cfell"&&amounts==1&&f.rs.back().amount==50);   // the ledger's own copy: its amount set
     // After a load it is found again where it lies.
     Game g("bob");g.porter={150,0,0};auto h=g.add(Crate,7,1,141,-3,0);boot(g,false);g.core.feed(200,feedOf({R"({"id":"cfell","hash":77,"where":"post","holder":"","carrier":"post-4242-19","x":140,"y":0,"z":0,"area":226,"changed":1,"life":[1,0.5]})"}),g.now);
     o=g.tick();CHECK(g.core.caseOf(h)=="cfell"&&countOf(o,Action::Create)==0);}
    // Far from the post bob's take is refused; at it (the menu closed) he has it.
    const auto ys=y->slot;b.set(ys,2,300,0,0);o=pump(b);CHECK(find(o,Op::Take));CHECK(server.find(id)->where=="post");
    at["bob"]={150,0,0};b.porter={150,0,0};b.menu=Menu::Open;for(int k=0;k<60;++k){o=pump(b);CHECK(!find(o,Op::Take));}
    b.menu=Menu::Closed;for(int k=0;k<300&&server.find(id)->where=="post";++k)pump(b);
    c=server.find(id);CHECK(c&&c->where=="porter"&&c->holder=="bob"&&b.rec(ys));
    // Ann's game learns bob has it: the record in its post goes.
    feed(a);pump(a);CHECK(!a.rec(x)&&a.count(Crate)==0);
}
// A MULE post is the camp's, never the porter's storage: its contents are not named in a hello (the server would adopt the camp's
// loot as his). After a load the record in the post is the case the ledger has there, and a
// MULE that takes it out of the post again is reported by its authority.
static void postHello(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    auto inPost=[&](Game& g,uint32_t hash){auto h=g.add(hash,0,2,140,0,0);auto r=g.rec(h);r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;return h;};
    {Game g("ann");g.add(1,0,1,0,0,0);inPost(g,Crate);auto o=g.tick();const Request* h=find(o,Op::Hello);CHECK(h&&h->held.empty());}
    {Game g("ann");g.add(1,0,1,0,0,0);auto x=genRec(g,GenHash,2,140,0,0);auto r=g.rec(x);r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;
     auto o=g.tick();const Request* h=find(o,Op::Hello);CHECK(h&&h->held.empty());}   // nor the lost cargo a generator put there
    // A case of his own he put in a post is found again after the hello, by the ledger's shelf (matchLedger), as any storage.
    {Game g("ann");boot(g);auto h=inPost(g,Crate);
     g.core.feed(200,feedOf({R"({"id":"cmine","hash":77,"where":"shelf","holder":"ann","carrier":"post-4242-19","x":140,"y":0,"z":0,"area":226,"changed":1,"life":[1,0.5]})"}),g.now);
     auto o=g.tick();CHECK(g.core.caseOf(h)=="cmine"&&!has(o,Action::Delete)&&!find(o,Op::Put));}
    // A load: the record in the post is matched to the post case, not made again.
    Game g("ann");boot(g);const std::string post=R"({"id":"cpost","hash":77,"where":"post","holder":"","carrier":"post-4242-19","x":140,"y":0,"z":0,"area":226,"changed":1,"life":[1,0.5]})";
    g.porter={130,0,0};g.core.feed(200,feedOf({post}),g.now);auto h=inPost(g,Crate);auto o=g.tick();
    CHECK(g.core.caseOf(h)=="cpost"&&!has(o,Action::Create)&&!has(o,Action::Delete));
    o=g.tick();CHECK(!has(o,Action::Create)&&g.count(Crate)==1);
    // Its MULE takes it out again: the authority reports the MULE.
    auto r=g.rec(h);r->carrier=8;r->mule=uuid;r->muleAuthority=true;o=g.tick();const Request* put=find(o,Op::Put);
    CHECK(put&&put->where=="mule"&&put->carrier==uuid&&put->fromWhere=="post");
}
// A stolen case its MULE keeps too long goes home to the MULE post nearest the MULE: sent by the game that runs that MULE, only with no
// porter near the MULE, after Config::homeAfterMs. The record on the MULE goes when the server has it in the post, and the copy is made
// there; a refusal leaves it with the MULE. On the MULEs' truck it stays the MULE's; taken off by the porter it is his.
static void muleHome(){
    const std::string uuid="0123456789abcdef0123456789abcdef",stolen=cj("cstolen","mule",uuid,100,0,0,Crate);
    auto setup=[&](Game& g){boot(g);g.mules={{uuid,{100,0,0}}};g.posts={{"post-562-19",{300,0,0}},{"post-561-19",{150,0,0}}};
        auto h=g.add(Crate,0,2,100,0,0);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;
        g.core.feed(200,feedOf({stolen}),g.now);g.tick();CHECK(g.core.caseOf(h)=="cstolen");return h;};
    auto logged=[&](Game& g,const std::string& what){unsigned n=0;for(auto& l:g.logs)if(l.find(what)!=std::string::npos)++n;return n;};
    auto homeOf=[](const std::vector<Request>& v)->const Request*{for(auto& q:v)if(q.op==Op::Put&&q.where=="post")return &q;return nullptr;};
    {Game g("ann");auto h=setup(g);
     auto reqs=g.collect(239000,1000);CHECK(!homeOf(reqs)&&g.rec(h));
     reqs=g.collect(2000,1000);const Request* q=homeOf(reqs);
     CHECK(q&&q->id=="cstolen"&&q->carrier=="post-561-19"&&q->at==std::array<double,3>{150,0,0}&&q->fromWhere=="mule"&&q->fromHolder==uuid);
     if(!q)return;CHECK(g.rec(h));   // nothing goes before the server has it
     const std::string post=R"({"id":"cstolen","hash":77,"where":"post","holder":"","carrier":"post-561-19","x":150,"y":0,"z":0,"area":226,"changed":5,"life":[1,0.5]})";
     g.core.reply(q->tag,200,okOf(post),g.now);auto o=g.tick();auto ip=act(o.actions,Action::IntoPost);
     CHECK(ip&&ip->slot==h&&ip->post=="post-561-19"&&g.rec(h)&&!has(o,Action::Delete)&&!has(o,Action::Create)&&!find(o,Op::Put));
     // The game did not put it there: after Config::intoPostWaitMs the record on the MULE goes and the copy is made at the post.
     std::vector<Action> acts;for(int k=0;k<60;++k){o=g.tick();for(auto& a:o.actions)acts.push_back(a);CHECK(!find(o,Op::Put));}
     auto mk=act(acts,Action::Create);CHECK(!g.rec(h)&&act(acts,Action::Delete)&&mk&&mk->post=="post-561-19"&&mk->at==std::array<double,3>{150,0,0});
     CHECK(logged(g,"taken home to post-561-19")==1);}
    // The game puts it in the post: it stays, the case's record there, nothing else made or reported.
    {Game g("ann");g.intoPost=true;auto h=setup(g);auto reqs=g.collect(241000,1000);const Request* q=homeOf(reqs);CHECK(q);if(!q)return;
     g.core.reply(q->tag,200,okOf(R"({"id":"cstolen","hash":77,"where":"post","holder":"","carrier":"post-561-19","x":150,"y":0,"z":0,"area":226,"changed":5,"life":[1,0.5]})"),g.now);
     std::vector<Action> acts;std::vector<Request> rq;for(int k=0;k<100;++k){auto o=g.tick();for(auto& a:o.actions)acts.push_back(a);for(auto& r:o.requests)rq.push_back(r);}
     CHECK(g.rec(h)&&g.rec(h)->carrier==9&&g.core.caseOf(h)=="cstolen"&&!act(acts,Action::Delete)&&!act(acts,Action::Create)&&!find(rq,Op::Put)&&!find(rq,Op::Take));}
    // Refused: the MULE keeps it and it is asked again later.
    {Game g("ann");auto h=setup(g);auto reqs=g.collect(241000,1000);const Request* q=homeOf(reqs);CHECK(q);if(!q)return;
     g.core.reply(q->tag,403,R"({"format":1,"code":"far","case":)"+stolen+"}",g.now);g.collect(1000);CHECK(g.rec(h)&&g.core.caseOf(h)=="cstolen");
     reqs=g.collect(50000,1000);CHECK(!homeOf(reqs));reqs=g.collect(11000,1000);CHECK(homeOf(reqs)&&g.rec(h));}
    // A MULE nobody claimed runs in every game near it: the game whose MULE has it takes it home, even with another porter nearer; a
    // game whose MULE never had it waits twice as long, and then only when its porter is the nearest; a claimed one, its runner.
    {Game g("ann");setup(g);g.others={{170,0,0}};CHECK(homeOf(g.collect(241000,1000)));}
    {Game g("ann");boot(g);g.mules={{uuid,{100,0,0}}};g.posts={{"post-561-19",{150,0,0}}};g.core.feed(200,feedOf({stolen}),g.now);
     CHECK(!homeOf(g.collect(479000,1000)));CHECK(homeOf(g.collect(2000,1000)));}
    {Game g("ann");boot(g);g.mules={{uuid,{100,0,0}}};g.posts={{"post-561-19",{150,0,0}}};g.others={{170,0,0}};g.core.feed(200,feedOf({stolen}),g.now);
     CHECK(!homeOf(g.collect(600000,1000)));}
    {Game g("ann");setup(g);g.others={{170,0,0}};g.mules[0].claimed=true;CHECK(homeOf(g.collect(300000,1000)));}
    {Game g("ann");setup(g);g.porter={-50,0,0};g.others={{-80,0,0}};CHECK(homeOf(g.collect(300000,1000)));}
    // Another game took it home (or its MULE delivered it): this game's record on the MULE, or on the MULEs' truck, goes and the
    // copy at the post is made; the record a MULE takes out of the post again is reported.
    for(uint8_t carrier:{uint8_t(8),uint8_t(3)}){Game g("ann");auto h=setup(g);g.rec(h)->carrier=carrier;g.porter={140,0,0};
     g.core.feed(200,feedOf({R"({"id":"cstolen","hash":)"+std::to_string(Crate)+R"(,"where":"post","holder":"","carrier":"post-561-19","x":150,"y":0,"z":0,"area":226,"changed":6,"life":[1,0.5]})"}),g.now);
     std::vector<Action> acts;std::vector<Request> rq;for(int k=0;k<20;++k){auto o=g.tick();for(auto& a:o.actions)acts.push_back(a);for(auto& r:o.requests)rq.push_back(r);}
     auto mk=act(acts,Action::Create);
     CHECK(!g.rec(h)&&mk&&mk->post=="post-561-19"&&!find(rq,Op::Put));}
    // Another game runs the MULE; a porter (his own or another's) by the MULE; no post near: nothing.
    {Game g("ann");setup(g);g.mules.clear();CHECK(!homeOf(g.collect(300000,1000)));}
    {Game g("ann");setup(g);g.porter={90,0,0};CHECK(!homeOf(g.collect(300000,1000)));g.porter={0,0,0};CHECK(homeOf(g.collect(2000,1000)));}
    {Game g("ann");setup(g);g.mules[0].claimed=true;g.others={{110,0,0}};CHECK(!homeOf(g.collect(300000,1000)));}
    {Game g("ann");setup(g);g.posts={{"post-9-19",{500,0,0}}};CHECK(!homeOf(g.collect(300000,1000))&&logged(g,"no MULE post stands within")==1);}
    // The post is the one nearest where the server has the case (100), not where the MULE walks in this game (now 400): the server takes a
    // home within 250 m of its own place (live mcr2: refused as far).
    {Game g("ann");setup(g);g.mules[0].at={400,0,0};g.posts={{"post-9-19",{420,0,0}},{"post-561-19",{150,0,0}}};
     auto reqs=g.collect(241000,1000);const Request* q=homeOf(reqs);CHECK(q&&q->carrier=="post-561-19");}
    // The MULEs load it onto their truck: still the MULE's, never his vehicle; it goes home from there too.
    {Game g("ann");auto h=setup(g);auto r=g.rec(h);r->carrier=3;r->carrierId=0x20009;auto reqs=g.collect(5000);
     CHECK(!find(reqs,Op::Put)&&!find(reqs,Op::Take)&&g.rec(h));
     reqs=g.collect(240000,1000);const Request* q=homeOf(reqs);CHECK(q&&q->carrier=="post-561-19"&&g.logs.size()&&logged(g,"on this game's MULE")==1);}
    // Live mci3: the MULE got off its truck and fought the porter at his standoff for 15 minutes while the truck stood parked 41 m from
    // him with the case. The case is on the truck: no porter at the truck (15 m) is the rule, not one by the MULE; nor need the MULE
    // still be in this game's list (it may be down or gone) when this game is the custodian whose record is on the truck.
    auto onTruck=[&](Game& g,std::array<double,3> truck){boot(g);g.posts={{"post-561-19",{150,0,0}}};
        auto h=g.add(Crate,0,2,truck[0],truck[1],truck[2]);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;
        g.core.feed(200,feedOf({custody(cj("ctruck","mule",uuid,truck[0],truck[1],truck[2],Crate),"ann")}),g.now);g.tick();
        r=g.rec(h);if(!r)return h;r->carrier=3;r->carrierId=0x20009;g.tick();return h;};
    {Game g("ann");g.porter={0,0,0};g.mules={{uuid,{-20,0,0}}};auto h=onTruck(g,{41,0,0});CHECK(g.rec(h)&&g.core.caseOf(h)=="ctruck");
     auto reqs=g.collect(241000,1000);const Request* q=homeOf(reqs);CHECK(q&&q->carrier=="post-561-19"&&logged(g,"on this game's MULE truck")==1);}
    {Game g("ann");g.porter={30,0,0};g.mules={{uuid,{300,0,0}}};onTruck(g,{41,0,0});CHECK(!homeOf(g.collect(300000,1000)));
     g.porter={0,0,0};CHECK(homeOf(g.collect(2000,1000)));}
    {Game g("ann");g.porter={0,0,0};onTruck(g,{41,0,0});CHECK(homeOf(g.collect(241000,1000)));}
    {Game g("bob");g.porter={0,0,0};auto h=onTruck(g,{41,0,0});CHECK(!homeOf(g.collect(300000,1000))&&!g.rec(h));}   // ann's custody: bob's copy goes, hers to take home
    // He takes it off the MULE (or its truck) with the menu: it lies by him for a moment, then it is his.
    {Game g("ann");auto h=setup(g);g.set(h,2,100,0,0);g.porter={101,0,0};auto o=g.tick();const Request* put=find(o,Op::Put);
     CHECK(put&&put->where=="ground"&&put->at==std::array<double,3>{101,0,0}&&g.rec(h));}
}
// Live mcs1, with the server: the porter made the case and stood 155 m off; the camp's MULE took it (the first report refused, as the old
// 150 m rule did), then the MULEs loaded it onto their truck, which drove its round. The truck is the MULE's custody, wherever the porter
// stands: reported `mule` from there, followed while it drives, and taken home to the post near where the server has it.
static void muleTruckTheft(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    world::cases::Store server;Game a("ann");a.porter={160,0,0};boot(a);
    std::array<double,3> annAt{160,0,0};
    auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{annAt[0],annAt[1],annAt[2],0,226,int64_t(a.now/1000),true};};
    std::vector<std::string> refusals;
    auto pump=[&](unsigned dt=100,bool refuseMule=false){auto o=a.tick(dt);for(auto& q:o.requests){
        if(refuseMule&&q.op==Op::Put&&q.where=="mule"){a.core.reply(q.tag,403,R"({"format":1,"code":"not-yours"})",a.now);refusals.push_back(q.where);continue;}
        auto ans=server.say(a.me,json::parse(body(q)),int64_t(a.now/1000),lookup,0,1);if(ans.status!=200)refusals.push_back(q.where+" "+std::to_string(ans.status));a.core.reply(q.tag,ans.status,ans.body.dump(),a.now);}return o;};
    auto feed=[&]{a.core.feed(200,server.read(a.me,0,226,a.porter[0],a.porter[2],3000,int64_t(a.now/1000),lookup,0).dump(),a.now);};
    auto made=server.say("ann",json::parse(R"({"op":"make","ref":1,"hash":77,"item":0,"life":[1,0.5],"where":"ground","x":5,"y":0,"z":0,"area":226})"),int64_t(a.now/1000),lookup,0,1);
    CHECK(made.status==200);const std::string id=made.body.get("case").get("id").string();
    feed();a.tick();a.tick();auto* rec=a.hashed(Crate,1);const uint64_t x=rec?rec->slot:0;CHECK(x&&a.core.caseOf(x)==id);if(!x)return;
    // The MULE takes it; the first report is refused.
    auto r=a.rec(x);r->state=2u<<8;r->carrier=8;r->mule=uuid;r->muleAuthority=true;r->position={7,0,0};
    pump(100,true);CHECK(refusals.size()==1&&server.find(id)->where=="ground");
    // Onto the MULEs' truck (carrier 3), 300 m on, before the report is asked again.
    r=a.rec(x);r->carrier=3;r->carrierId=0x20009;r->position={300,0,0};
    for(int k=0;k<200&&server.find(id)->where!="mule";++k)pump();
    auto c=server.find(id);CHECK(c&&c->where=="mule"&&c->holder==uuid&&c->custodian=="ann"&&c->at.x==300);
    CHECK(refusals.size()==1&&a.rec(x)&&a.core.caseOf(x)==id);   // no more refusals; the record stays on the truck
    // The truck drives on: its place follows on the server.
    a.rec(x)->position={330,0,0};for(int k=0;k<80;++k)pump();CHECK(server.find(id)->at.x==330);
    // Four minutes on, with no porter by it: home to the post near the truck, the truck's record goes, the copy is made at the post.
    a.mules={{uuid,{330,0,0}}};a.posts={{"post-562-19",{360,0,0}},{"post-560-19",{100,0,0}}};
    for(int k=0;k<260&&server.find(id)->where!="post";++k)pump(1000);
    c=server.find(id);CHECK(c&&c->where=="post"&&c->carrier=="post-562-19"&&c->holder.empty());
    feed();for(int k=0;k<60;++k)pump();
    CHECK(!a.rec(x)&&a.count(Crate)==1&&a.hashed(Crate,1)&&a.hashed(Crate,1)->position==std::array<double,3>{360,0,0});
    CHECK(refusals.size()==1);
}
// A record the porter took back from a MULE and then loaded onto his own truck is his vehicle's, not the MULEs' truck.
static void ownTruckAfterMule(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    Game g("ann");boot(g);g.porter={100,0,0};
    auto h=g.add(Crate,0,2,100,0,0);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;
    g.core.feed(200,feedOf({cj("cback","mule",uuid,100,0,0,Crate,"",1)}),g.now);g.tick();CHECK(g.core.caseOf(h)=="cback");
    // Taken off the MULE with the menu: the ledger hears `put ground` by him, then his take.
    r=g.rec(h);r->carrier=mod::cargo::CarrierPlayer;auto o=g.tick();const Request* put=find(o,Op::Put);CHECK(put&&put->where=="ground");if(!put)return;
    g.core.reply(put->tag,200,okOf(cj("cback","ground","",100,0,0,Crate,"",2)),g.now);
    std::vector<Request> reqs=g.collect(3000);const Request* take=find(reqs,Op::Take);CHECK(take);if(!take)return;
    g.core.reply(take->tag,200,okOf(cj("cback","porter","ann",100,0,0,Crate,"",3)),g.now);g.tick();
    // Onto his own truck.
    r=g.rec(h);r->carrier=3;r->carrierId=0x2000b;reqs=g.collect(3000);put=find(reqs,Op::Put);
    CHECK(put&&put->where=="vehicle"&&put->carrier==std::to_string(0x2000b));
}
// Live mci2, with the server: an unclaimed MULE runs in both games. Bob's (far) copy of the MULE took his copy of the crate while it lay
// on the ground (kept: his world alone saw it); then ann's MULE took the case and her game reported it, so the server names her the
// custodian. Bob's copy goes at once, wherever his MULE copy has it (on it, or put in its post), and he reports nothing; when ann's game
// takes it home he has the copy at the post.
static void muleCustody(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    for(bool landed:{true,false}){
        world::cases::Store server;Game a("ann"),b("bob");a.porter={150,0,0};b.porter={-200,0,0};boot(a);boot(b);
        a.others={b.porter};b.others={a.porter};
        std::map<std::string,std::array<double,3>> at{{"ann",a.porter},{"bob",b.porter}};
        auto lookup=[&](const std::string& who,const std::string&,const std::string&){auto p=at[who];return world::cases::Place{p[0],p[1],p[2],0,226,int64_t(a.now/1000),true};};
        std::vector<std::string> refused;
        auto pump=[&](Game& g,unsigned dt=100){auto o=g.tick(dt);for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup,0,1);
            if(ans.status!=200)refused.push_back(g.me+" "+opName(q.op)+" "+q.where);g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}return o;};
        auto feed=[&](Game& g){g.core.feed(200,server.read(g.me,0,226,g.porter[0],g.porter[2],3000,int64_t(g.now/1000),lookup,0).dump(),g.now);};
        auto made=server.say("ann",json::parse(R"({"op":"make","ref":1,"hash":77,"item":0,"life":[1,0.5],"where":"ground","x":5,"y":0,"z":0,"area":226})"),int64_t(a.now/1000),lookup,0,1);
        CHECK(made.status==200);const std::string id=made.body.get("case").get("id").string();
        feed(a);feed(b);for(int k=0;k<3;++k){pump(a);pump(b);}
        auto* ra=a.hashed(Crate,1);auto* rb=b.hashed(Crate,1);CHECK(ra&&rb);if(!ra||!rb)return;
        const uint64_t x=ra->slot,y=rb->slot;CHECK(a.core.caseOf(x)==id&&b.core.caseOf(y)==id);
        // Bob's MULE copy takes his copy (and, landed, puts it in its post): nothing is reported, the server keeps it on the ground.
        auto r=b.rec(y);r->state=2u<<8;r->carrier=8;r->mule=uuid;r->muleAuthority=true;r->position={20,0,0};
        for(int k=0;k<30;++k){auto o=pump(b);CHECK(!find(o,Op::Put)&&!has(o,Action::Delete));}
        if(landed){r=b.rec(y);r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;r->position={140,0,0};
            for(int k=0;k<30;++k){auto o=pump(b);CHECK(!find(o,Op::Put)&&!has(o,Action::Delete));}}
        CHECK(server.find(id)->where=="ground"&&b.rec(y));
        // Ann's MULE takes the case: her game reports it and is its custodian.
        r=a.rec(x);r->state=2u<<8;r->carrier=8;r->mule=uuid;r->muleAuthority=true;r->position={20,0,0};
        for(int k=0;k<5;++k)pump(a);
        auto c=server.find(id);CHECK(c&&c->where=="mule"&&c->holder==uuid&&c->custodian=="ann");
        // Bob's game hears it: his copy goes, and he reports nothing (no move of his MULE copy, no landing).
        feed(b);std::vector<Request> rq;for(int k=0;k<20;++k){auto o=pump(b);for(auto& q:o.requests)rq.push_back(q);}
        CHECK(!b.rec(y)&&b.count(Crate)==0&&!find(rq,Op::Put)&&refused.empty());
        for(int k=0;k<100;++k){auto o=pump(b);CHECK(!has(o,Action::Create)&&!find(o,Op::Put));}
        CHECK(b.count(Crate)==0&&a.rec(x)&&a.core.caseOf(x)==id);
        // Four minutes on ann's game takes it home; bob has the copy at the post.
        a.mules={{uuid,{20,0,0}}};a.posts={{"post-4242-19",{140,0,0}}};
        for(int k=0;k<260&&server.find(id)->where!="post";++k)pump(a,1000);
        c=server.find(id);CHECK(c&&c->where=="post"&&c->carrier=="post-4242-19");
        feed(b);std::vector<Action> acts;for(int k=0;k<5;++k){auto o=pump(b);for(auto& q:o.actions)acts.push_back(q);}
        auto mk=act(acts,Action::Create);CHECK(mk&&mk->post=="post-4242-19"&&b.count(Crate)==1&&refused.empty());
    }
    // The custodian itself lands it at once, even with another porter nearer the MULE's place (the nearest rule is for a case nobody
    // is the custodian of now).
    {Game g("ann");boot(g);g.porter={200,0,0};g.others={{150,0,0}};
     g.core.feed(200,feedOf({custody(cj("cmine","mule",uuid,0,0,0),"ann")}),g.now);g.tick();
     auto h=g.add(Crate,0,2,0,0,0);auto r=g.rec(h);r->type=0;r->mule=uuid;r->muleAuthority=true;r->carrier=8;
     CHECK(!find(g.collect(3000),Op::Put)&&g.core.caseOf(h)=="cmine");
     r=g.rec(h);if(r){r->carrier=9;r->carrierId=0x123;r->postConstruction=4242;r->postSlot=mod::worldpost::SlotPrivate;r->position={20,0,0};}
     auto rq=g.collect(2000);bool landed=false;for(auto& q:rq)landed=landed||(q.op==Op::Put&&q.where=="post");CHECK(landed);}
}
// A refusal is logged whole, with what was asked and where the porter stood (live mcs1: the line was cut 160 characters in).
static void answerLines(){
    Request q;q.op=Op::Put;q.id="c1";q.fromWhere="ground";q.where="mule";q.carrier="0123456789abcdef0123456789abcdef";q.at={1432.5,134.9,221.8};q.area=200;
    const std::string asked=describe(q);
    CHECK(asked=="ground -> mule 0123456789abcdef0123456789abcdef at 1432.5,134.9,221.8 area 200");
    const std::string refusal=R"({"format":1,"code":"not-yours","case":{"id":"c1","hash":125983117,"item":0,"life":[900,900],"amount":40,"owner":"zygo_x","where":"ground","holder":"","carrier":"","x":1432.09839,"y":133.7789,"z":223.378296,"area":200,"lease":"","mission":0,"tail":"the end"}})";
    CHECK(refusal.size()>200);
    const std::string line=answerLine("put","c1",asked+"; porter at 1500.0,134.0,80.0",403,refusal);
    CHECK(line=="CASES put c1 ("+asked+"; porter at 1500.0,134.0,80.0) -> status 403 (not-yours): "+refusal);
    CHECK(answerLine("put","c1","",200,refusal)=="CASES put c1 -> status 200");   // a success stays one short line
    CHECK(answerLine("take","c2","",403,"not json\nat all")=="CASES take c2 -> status 403: not json at all");
}
// Joiner cargo, stage 1: the launcher's origin and host save id ride on the hello (and on nothing else), only when it said so.
static void joinerMarker(){
    Config c;c.origin="host-save";c.generation="1a2b3c4d-244349";
    Game g("me",c);g.add(1,0,1,0,0,0);g.add(Crate,7,2,100,100,20);
    auto o=g.tick();const Request* h=find(o,Op::Hello);CHECK(h&&h->origin=="host-save"&&h->generation=="1a2b3c4d-244349");
    if(h){auto d=json::parse(body(*h));CHECK(d.get("origin").string()=="host-save"&&d.get("generation").string()=="1a2b3c4d-244349"&&d.get("held").items().size()==1);}
    Game own("me");own.add(Crate,7,2,100,100,20);o=own.tick();h=find(o,Op::Hello);CHECK(h&&h->origin.empty()&&!json::parse(body(*h)).has("origin")&&!json::parse(body(*h)).has("generation"));
    Request q;q.op=Op::Hello;q.origin="host-save";CHECK(!json::parse(body(q)).has("origin"));   // an origin without a host save id is not sent
    // The marker is read back from the answer.
    CHECK(parseHello(200,R"({"format":1,"first":true,"answers":[]})").first&&!parseHello(200,R"({"format":1,"answers":[]})").first);
    // Every hello of the game names it (after a load too): the server de-duplicates.
    Game l("me",c);l.add(Crate,7,2,100,100,20);o=l.tick();h=find(o,Op::Hello);if(h)l.core.reply(h->tag,200,noAnswers(),l.now);l.tick();l.loads++;o=l.tick();h=find(o,Op::Hello);CHECK(h&&h->origin=="host-save");
}
// Joiner cargo through the real server store: a first hello of a game started from the host's save puts the copy aside (stash first,
// answer, then the game deletes, then it confirms), keeps gear and units, survives a lost answer, and the stash gives the items back.
struct JoinerLab {
    world::cases::Store server;Game g;
    static Config config(){Config c;c.origin="host-save";c.generation="1a2b3c4d-244349";return c;}
    explicit JoinerLab(const std::string& mode,Config c=config(),const std::string& fallback="host"):g("bob",c){
        world::cases::Store::Joiner j;j.mode=mode;j.fallback=fallback;j.timeout=30;server.joiner(j);
        g.add(Crate,0,2,100,100,20);        // a carried crate: the host's copy
        g.add(Other,1,2,100,100,20);        // a carried weapon (kind 1): gear
        g.add(Crate+1,0,2,100,100,20);      // another crate
        for(auto& r:g.rs)if(r.hash==Crate)r.amount=4;}
    world::cases::Place place(){return world::cases::Place{0,0,0,0,226,int64_t(g.now/1000),true};}
    Output pump(bool deliver=true){
        auto lookup=[&](const std::string&,const std::string&,const std::string&){return place();};
        auto o=g.tick();
        for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup);
            if(deliver)g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}
        return o;}
    void feed(){auto lookup=[&](const std::string&,const std::string&,const std::string&){return place();};g.core.feed(200,server.read(g.me,0,226,0,0,3000,int64_t(g.now/1000),lookup,0).dump(),g.now);}
};
// From the group's menu: one thing of what waits, and back again; what came of it is told to the menu and to nobody else.
static void askedFor(){
    JoinerLab L("order");const auto pumps=[&](int n){for(int i=0;i<n;++i)L.pump();};pumps(4);CHECK(L.server.stashedItems("bob")==2&&L.server.stashOf("bob"));if(!L.server.stashOf("bob"))return;
    const std::string batch=L.server.stashOf("bob")->at(0).id;const size_t said=L.g.notices.size();
    L.g.core.ask({7,false,batch,{1},{}});pumps(8);auto t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].id==7&&t[0].status==200&&t[0].moved==1&&L.g.core.takeTold().empty()&&L.g.notices.size()==said);
    CHECK(L.g.count(Crate)+L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==1);
    // What he has with him, and which of it is that case.
    std::string id;size_t with=0;for(auto& m:L.g.core.mine()){CHECK(m.is==Core::Mine::With);++with;if(m.hash==Crate||m.hash==Crate+1)id=m.id;}CHECK(with==2&&!id.empty());
    // No answer: said, and not tried again behind his back.
    L.g.core.ask({8,true,{},{},{id}});{auto o=L.g.tick();for(auto& q:o.requests)if(q.op==Op::Aside)L.g.core.reply(q.tag,0,"",L.g.now);}t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].status==0);pumps(4);CHECK(L.g.count(Crate)+L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==1);
    L.g.core.ask({9,true,{},{},{id}});pumps(4);t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].id==9&&t[0].status==200&&t[0].moved==1);
    CHECK(L.g.count(Crate)+L.g.count(Crate+1)==0&&L.g.count(Other)==1&&L.server.stashedItems("bob")==2);
    // Refused: the record stays, the reason is told.
    L.g.core.ask({10,true,{},{},{"c999"}});pumps(3);t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].status==404&&t[0].code=="missing"&&L.g.count(Other)==1);
    L.g.core.ask({11,false,"nobatch",{},{}});pumps(3);t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].status==404&&L.g.notices.size()==said);
    // What somebody else holds is not his, though the record is still here.
    L.g.core.ask({12,false,{},{},{}});pumps(8);id.clear();size_t before=0;for(auto& m:L.g.core.mine()){++before;if(m.hash==Crate)id=m.id;}CHECK(before==3&&!id.empty());
    L.g.core.feed(200,feedOf({cj(id,"porter","ann",0,0,0,Crate,"",99999999999)}),L.g.now);size_t after=0;for(auto& m:L.g.core.mine()){++after;CHECK(m.id!=id);}CHECK(after==2);
}
// What he had on him when the save was written, and has given away, put down or used up since. He starts again from that save: nothing is there twice,
// and what he used up himself is his again, as after any load.
static void carriedInSave(){
    world::cases::Store server;server.book="77";
    auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,20,true};};
    auto pump=[&](Game& g,int n){for(int i=0;i<n;++i){auto o=g.tick();for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup);g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}
        g.core.feed(200,server.read(g.me,0,226,0,0,3000,int64_t(g.now/1000),lookup,0).dump(),g.now);}};
    // Five of one kind and one of another, all of them cases of the ledger by now: set down once and picked up again.
    Game ann("ann");std::vector<uint64_t> all;for(int i=0;i<6;++i)all.push_back(ann.add(i<5?Crate:Other,0,2,0,0,0));
    pump(ann,4);for(size_t i=0;i<all.size();++i)ann.set(all[i],1,2+double(i),0,0);
    pump(ann,40);for(auto s:all)ann.set(s,2,0,0,0);
    pump(ann,40);CHECK(server.size()==6);if(server.size()!=6)return;
    std::vector<std::string> id;for(auto s:all)id.push_back(ann.core.caseOf(s));
    for(auto& i:id){CHECK(!i.empty()&&server.find(i)&&server.find(i)->where=="porter");if(i.empty())return;}
    const auto save=ann.rs;const auto known=ann.core.holds();CHECK(known.size()==6&&ann.core.ended().empty());
    // Since then: the first used up, the second set down and taken by Bob, the third set down.
    ann.rs.erase(std::remove_if(ann.rs.begin(),ann.rs.end(),[&](const Record& r){return r.slot==all[0];}),ann.rs.end());pump(ann,6);CHECK(server.find(id[0])->where=="gone"&&ann.core.ended()==std::vector<std::string>{"77:"+id[0]}&&ann.core.endedVersion()==1);
    ann.set(all[1],1,3,0,0);ann.set(all[2],1,4,0,0);pump(ann,40);CHECK(server.find(id[1])->where=="ground"&&server.find(id[2])->where=="ground");
    auto say=[&](const char* who,const std::string& i,const char* op){auto d=json::Value::object();d.set("op",op);d.set("id",i);const auto* c=server.find(i);auto f=json::Value::object();f.set("where",c->where);f.set("holder",c->holder);d.set("from",f);return server.say(who,d,int64_t(ann.now/1000),lookup).status;};
    CHECK(say("bob",id[1],"take")==200);
    auto again=[&](std::vector<Saved> before,std::vector<std::string> ended){Game g("ann");g.rs=save;g.nextSlot=0x9000;g.nextIndex=100;g.now=ann.now+5000;g.core.saved(std::move(before));g.core.ended(std::move(ended));pump(g,30);return g;};
    auto carried=[](Game& g,uint32_t hash){int n=0;for(auto& r:g.rs)n+=r.hash==hash&&mod::cargo::location(r)==2;return n;};
    {auto g=again(known,ann.core.ended());
     CHECK(carried(g,Crate)==3&&carried(g,Other)==1);                                                       // the used one, the fourth, the fifth
     CHECK(g.core.caseOf(all[0]).empty()&&g.core.caseOf(all[3])==id[3]&&g.core.caseOf(all[4])==id[4]&&g.core.caseOf(all[5])==id[5]);
     CHECK(server.find(id[1])->holder=="bob"&&server.find(id[2])->where=="ground"&&g.count(Crate)==4);}     // ... and the third where he set it down
    // The server's owner put an older world back: a number he had ended is a case of his again.
    {auto g=again(known,{"77:"+id[3],"77:"+id[0]});CHECK(g.core.caseOf(all[3])==id[3]&&g.core.ended()==std::vector<std::string>{"77:"+id[0]});}
    // He loads an older one of his saves: its own note counts, not the newest one's. A note of which half is not to be found loses against one that is all here.
    {auto from=[&](std::vector<std::vector<Saved>> notes){Game g("ann");g.rs=save;g.nextSlot=0x9000;g.nextIndex=100;g.now=ann.now+5000;g.core.saves(std::move(notes));g.core.ended(ann.core.ended());pump(g,30);return carried(g,Crate);};
     auto few=known;few.resize(1);auto other=known;for(size_t i=0;i<other.size();++i)if(i%2)other[i].slot+=0x5000;auto lone=known;lone.erase(lone.begin()+1,lone.end());lone[0].slot+=0x5000;
     CHECK(from({known})==3&&from({{},known})==3&&from({lone,{},other,known,few})==3&&from({known,{},few})==3);
     CHECK(from({{}})==from({{},lone}));}                                                                    // nothing of that note is here: the newest
    // Used up by somebody else: gone from his save too.
    CHECK(say("bob",id[1],"gone")==200);{auto g=again(known,{"77:"+id[0],"76:"+id[1]});CHECK(carried(g,Crate)==3&&g.core.caseOf(all[0]).empty());}
}
// He fetches a thing and has another of the same kind on him: he gets the second one (live gs48: the server had given it, and nothing came).
static void fetchedSecond(){
    JoinerLab L("order");const auto pumps=[&](int n){for(int i=0;i<n;++i)L.pump();};pumps(4);CHECK(L.server.stashedItems("bob")==2&&L.server.stashOf("bob"));if(!L.server.stashOf("bob"))return;
    L.g.add(Crate,0,2,100,100,20);L.g.add(Crate+1,0,2,100,100,20);pumps(4);CHECK(L.g.count(Crate)==1&&L.g.count(Crate+1)==1);
    L.g.core.ask({7,false,L.server.stashOf("bob")->at(0).id,{},{}});pumps(12);const auto t=L.g.core.takeTold();CHECK(t.size()==1&&t[0].moved==2);
    CHECK(L.g.count(Crate)==2&&L.g.count(Crate+1)==2);pumps(20);CHECK(L.g.count(Crate)==2&&L.g.count(Crate+1)==2&&L.server.stashedItems("bob")==0);
}
// What lies in his save and was a case: he starts again from that save after the others went on (live gs47: the thing a friend had taken lay there
// a second time, and so did the one that was used up).
static void lyingInSave(){
    world::cases::Store server;server.book="77";
    auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,20,true};};
    auto pump=[&](Game& g,int n){for(int i=0;i<n;++i){auto o=g.tick();for(auto& q:o.requests){auto ans=server.say(g.me,json::parse(body(q)),int64_t(g.now/1000),lookup);g.core.reply(q.tag,ans.status,ans.body.dump(),g.now);}
        g.core.feed(200,server.read(g.me,0,226,0,0,3000,int64_t(g.now/1000),lookup,0).dump(),g.now);}};
    auto down=[&](Game& g,uint64_t slot,double x){g.set(slot,1,x,0,0);};
    Game ann("ann");const auto one=ann.add(Crate,0,2,0,0,0),two=ann.add(Crate+1,0,2,0,0,0),three=ann.add(Other,0,2,0,0,0),four=ann.add(Crate+2,0,2,0,0,0);
    pump(ann,4);down(ann,one,2);down(ann,two,3);down(ann,three,4);down(ann,four,5);pump(ann,40);
    CHECK(server.size()==4&&ann.core.holds().size()==4);if(server.size()!=4)return;
    const auto save=ann.rs;const auto known=ann.core.holds();const std::string first=ann.core.caseOf(one),fourth=ann.core.caseOf(four);
    // The file it is kept in holds all of it, and nothing that is not whole.
    {const auto back=savedFrom(json::parse(savedDocument(known).dump()));CHECK(back.size()==4&&back[0].id==known[0].id&&back[0].slot==known[0].slot&&back[0].hash==known[0].hash&&back[0].book=="77"&&back[0].area==226&&back[0].at==known[0].at);
     CHECK(savedFrom(json::Value()).empty()&&savedFrom(json::parse(R"([5,{"book":"1","id":"c1","hash":5,"slot":"x"},{"book":"","id":"c1","hash":5,"slot":"1"}])")).empty());
     CHECK(endedFrom(endedDocument({"77:c1","77:c2"}))==std::vector<std::string>({"77:c1","77:c2"})&&endedFrom("{").empty()&&endedFrom(R"({"format":2,"ended":["a"]})").empty());}
    // Bob takes the first; Ann uses up the second, and picks up the fourth.
    auto say=[&](const char* who,const std::string& id,const char* op){auto d=json::Value::object();d.set("op",op);d.set("id",id);const auto* c=server.find(id);auto f=json::Value::object();f.set("where",c->where);f.set("holder",c->holder);d.set("from",f);return server.say(who,d,int64_t(ann.now/1000),lookup).status;};
    CHECK(say("bob",first,"take")==200&&say("ann",ann.core.caseOf(two),"gone")==200&&say("ann",fourth,"take")==200);
    auto again=[&](std::vector<Record> rs,std::vector<Saved> before){Game g("ann");g.rs=std::move(rs);g.nextSlot=0x9000;g.nextIndex=100;g.now=ann.now+5000;g.core.saved(std::move(before));pump(g,30);return g;};
    const size_t cases=server.size();
    auto g=again(save,known);
    CHECK(g.count(Crate)==0&&g.count(Crate+1)==0);                                                    // taken, used up: no second one
    CHECK(g.count(Other)==1&&!g.core.caseOf(three).empty()&&g.count(Crate+2)==1&&g.core.caseOf(four)==fourth);   // still lying; lying again
    CHECK(server.find(fourth)->where=="ground"&&server.find(first)->holder=="bob"&&server.size()==cases);
    // Another thing under the same number, or far from there, is not the case: it stays.
    auto rs=save;for(auto& r:rs){if(r.slot==one)r.hash=Crate+9;if(r.slot==two)r.position={400,0,0};}
    auto h=again(rs,known);CHECK(h.count(Crate+9)==1&&h.count(Crate+1)==1);
    // Another world has cases of the same names.
    auto other=known;for(auto& x:other)x.book="78";auto o=again(save,other);CHECK(o.count(Crate)==1&&o.count(Crate+1)==1);
    // Hours later the ledger has forgotten what was used up; its number still says that it was one of its own.
    const std::string second=ann.core.caseOf(two);ann.now+=3*3600*1000;for(int i=0;i<3;++i)server.read("bob",0,226,0,0,3000,int64_t(ann.now/1000)+i*60,lookup,0);
    CHECK(!second.empty()&&!server.find(second));auto late=again(save,known);CHECK(late.count(Crate+1)==0&&late.count(Other)==1);
}
// A case of his order that lies in his world and that nobody has carried: only his own game can say where.
static void ownGround(){
    Game a("ann");a.missions[M];boot(a);constexpr uint8_t Down=mod::cargo::InWorld;
    unitRec(a,0,2,100,100,20);unitRec(a,1,Down,40,5,60);unitRec(a,2,Down,41,5,60);const auto other=unitRec(a,4,Down,42,5,60);a.rec(other)->mission=M+1;a.add(Crate,5,Down,43,5,60);   // on his back; two on the ground; one of an order he does not have; one of no order
    a.core.feed(200,feedOf({uj(2,"ground","",500,5,500)}),a.now);a.applyActions=false;a.tick();                                                                                      // the ledger has the third, elsewhere
    size_t ground=0;for(auto& m:a.core.mine({M}))if(m.is==Core::Mine::Ground){++ground;CHECK(m.id==uid(1)&&m.mission==M&&m.hash==Crate&&m.at==(std::array<double,3>{40,5,60}));}
    CHECK(ground==1);
    // An order with a single case is none of the ledger's, and still one of his.
    ground=0;for(auto& m:a.core.mine({M+1}))if(m.is==Core::Mine::Ground){++ground;CHECK(m.id=="u"+std::to_string(M+1)+".4"&&m.mission==M+1);}CHECK(ground==1);
    for(auto& m:a.core.mine())CHECK(m.is!=Core::Mine::Ground);
}
static void joinerAside(){
    // The first steps of a new story: nothing on him but the spare boots on their clip, which are a crate by their kind. Nothing is asked. In the backpack they are cargo.
    for(int place:{15,10,18,1,9,19}){JoinerLab L("ask");L.g.rs.clear();const auto boots=L.g.add(Crate+9,0,2,100,100,20);if(auto* r=L.g.rec(boots)){r->carrier=mod::worldpost::CarrierSam;r->postSlot=uint8_t(place);}
        for(int i=0;i<4;++i)L.pump();
        CHECK(L.g.core.question().active==(place<10||place>18)&&L.g.count(Crate+9)==1&&L.server.stashedItems("bob")==0);}
    {JoinerLab L("order");L.pump();CHECK(L.g.count(Crate)==1);L.pump();   // hello out and answered; the next tick deletes the crates, the weapon stays
     CHECK(L.g.count(Crate)==0&&L.g.count(Crate+1)==0&&L.g.count(Other)==1);
     CHECK(L.server.stashedItems("bob")==2&&L.server.stashOf("bob")->at(0).items[0].amount==4);
     CHECK(L.server.stashOf("bob")->at(0).confirmed);   // the game told the server it deleted them
     bool told=false;for(auto& n:L.g.notices)told=told||n.find("put aside")!=std::string::npos;CHECK(told);
     // They come back: a case on the porter for each, made in the game with the condition and amount they had.
     L.g.core.restore();L.pump();L.feed();for(int i=0;i<6;++i)L.pump();
     CHECK(L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.g.count(Other)==1&&L.server.stashedItems("bob")==0);
     CHECK(L.g.hashed(Crate)&&L.g.hashed(Crate)->life[0]==1&&L.g.hashed(Crate)->amount==4);
     bool back=false;for(auto& n:L.g.notices)back=back||n.find("given back")!=std::string::npos;CHECK(back);}
    // A lost answer deletes nothing; the same hello sent again is answered the same way, and nothing is stashed twice.
    {JoinerLab L("order");auto o=L.g.tick();const Request* h=find(o,Op::Hello);CHECK(h);
     if(h){auto ans=L.server.say("bob",json::parse(body(*h)),int64_t(L.g.now/1000));CHECK(ans.status==200);L.g.core.reply(h->tag,0,"",L.g.now);}   // the answer never came
     CHECK(L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==2);
     auto o2=L.g.collect(4000);h=find(o2,Op::Hello);CHECK(h);
     if(h){auto ans=L.server.say("bob",json::parse(body(*h)),int64_t(L.g.now/1000));L.g.core.reply(h->tag,ans.status,ans.body.dump(),L.g.now);}
     L.g.tick();CHECK(L.g.count(Crate)==0&&L.g.count(Other)==1&&L.server.stashedItems("bob")==2&&L.server.stashOf("bob")->size()==1);}
    // Nothing is deleted while the hello is unanswered, whatever the rule.
    {JoinerLab L("order");auto o=L.g.tick();CHECK(find(o,Op::Hello)&&L.g.count(Crate)==1&&L.g.count(Crate+1)==1);}
    // A game started from its own save says no origin: nothing is put aside, and nothing is stashed.
    {JoinerLab L("order",Config{});L.pump();L.pump();CHECK(L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==0);}
    // `host`: today's behaviour.
    {JoinerLab L("host");L.pump();L.pump();CHECK(L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==0);}
    // The same host save again (a reload): nothing more goes.
    {JoinerLab L("order");L.pump();L.pump();L.g.add(Crate,0,2,100,100,20);L.g.loads++;L.pump();L.pump();CHECK(L.g.count(Crate)==1&&L.server.stashedItems("bob")==2);}
}
// The player's own things after a start from a friend's save (docs/design/group-story-save.md), through the real server store.
struct OwnLab {
    world::cases::Store server;std::optional<Game> g;uint64_t clock=10000;std::set<uint32_t> known;
    static Record* put(Game& g,uint32_t hash,uint8_t carrier,uint32_t construction,uint8_t slot,float life=1,float amount=0){
        const auto h=g.add(hash,0,2,100,100,20);auto* r=g.rec(h);r->carrier=carrier;r->postConstruction=construction;r->postSlot=slot;r->life[0]=life;r->amount=amount;if(carrier==3)r->carrierId=77;return r;}
    // His game before: boots at the clip, a grenade on the back, a crate in the dealer's locker, one on the truck; a crate on the facility's own shelf.
    static void before(Game& g){put(g,11,1,0,15,0.4f);put(g,12,1,0,1,1,5);put(g,13,7,205,19,1,7);put(g,14,3,0,0);put(g,15,7,205,22);}
    // The friend's save: boots at the clip, less worn; a gun; a crate in another locker; the facility's shelf.
    static void copy(Game& g){put(g,11,1,0,15,0.9f);put(g,21,1,0,3);put(g,22,7,201,19);put(g,15,7,205,22);}
    void start(void(*things)(Game&),OwnThings own={}){
        g.emplace("bob",[]{Config c;c.restoreKey="F9";return c;}());g->now=clock;g->intoPost=true;g->nextSlot=clock*16;g->lockers={{"term-205-19",{500,0,0}},{"term-201-19",{900,0,0}}};things(*g);if(own.any())g->core.own(std::move(own));}
    void pump(int n=1,bool deliver=true){for(int i=0;i<n;++i){auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,int64_t(g->now/1000),true};};
        auto o=g->tick();for(auto& q:o.requests){auto ans=server.say("bob",json::parse(body(q)),int64_t(g->now/1000),lookup);if(deliver)g->core.reply(q.tag,ans.status,ans.body.dump(),g->now);}
        clock=g->now;}}
    void feed(){auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,int64_t(g->now/1000),true};};g->core.feed(200,server.read("bob",0,226,0,0,3000,int64_t(g->now/1000),lookup,0).dump(),g->now);}
    Record* in(uint32_t hash,uint8_t carrier,uint32_t construction,uint8_t slot){for(auto& r:g->rs)if(r.hash==hash&&r.carrier==carrier&&r.postConstruction==construction&&r.postSlot==slot)return &r;return nullptr;}
};
static OwnThings ownOf(const std::vector<OwnItem>& items,const std::string& batch="b1",bool fresh=true,const std::string& choice="own"){OwnThings o;o.batch=batch;o.items=items;o.fresh=fresh;o.choice=choice;return o;}
static void ownThings(){
    OwnLab L;L.start(OwnLab::before);L.pump(3);
    // What the record of a save holds: everything that is his and no case of the ledger, with its place; not the facility's own shelf.
    auto mine=L.g->core.things();CHECK(mine.size()==4);
    const auto of=[&](uint32_t hash)->const OwnItem*{for(auto& x:mine)if(x.hash==hash)return &x;return nullptr;};
    CHECK(of(11)&&of(11)->where=="porter"&&of(11)->slot==15&&of(11)->life[0]==0.4f&&of(12)&&of(12)->amount==5&&of(13)&&of(13)->where=="shelf"&&of(13)->carrier=="term-205-19"&&of(13)->slot==0&&of(14)&&of(14)->where=="vehicle"&&of(14)->carrier=="77"&&!of(15));
    {const auto back=itemsFrom(json::parse(itemsDocument(mine).dump()));CHECK(back.size()==4);for(size_t i=0;i<back.size();++i)CHECK(back[i].hash==mine[i].hash&&back[i].life[0]==mine[i].life[0]&&back[i].amount==mine[i].amount&&back[i].where==mine[i].where&&back[i].carrier==mine[i].carrier&&back[i].slot==mine[i].slot);
     CHECK(itemsFrom(json::parse(R"([{"hash":0,"life":[1,1]},{"hash":5,"life":[1]},{"hash":5,"life":[1,1],"where":"shelf"},{"hash":5,"life":[1,1],"carrier":"x"},{"hash":5,"life":[1,1],"amount":-1},{"hash":5,"life":[1,1],"where":"ground"}])")).empty());}
    // A game without a server: the same things, read from the records alone; story cargo and what the world placed are not his.
    {OwnLab S;S.start(OwnLab::before);auto rs=S.g->rs;auto story=rs[0];story.hash=16;story.mission=230;auto map=rs[0];map.hash=17;map.origin[3]=9;auto made=rs[0];made.hash=18;made.generator=5;rs.insert(rs.end(),{story,map,made});
     const auto solo=thingsOf(rs);CHECK(itemsDocument(solo).dump()==itemsDocument(mine).dump());}
    const auto settled=[&]{
        CHECK(!L.g->hashed(21)&&!L.g->hashed(22));                                               // the friend's gun and stored crate are gone
        CHECK(L.g->count(11)==1&&L.in(11,1,0,15)&&L.in(11,1,0,15)->life[0]==0.4f);               // the boots stay on the clip, as worn as his
        CHECK(L.g->count(12)==1&&L.g->hashed(12)&&L.g->hashed(12)->amount==5&&L.g->hashed(12)->carrier==1);
        CHECK(L.g->count(13)==1&&L.in(13,7,205,19)&&L.in(13,7,205,19)->amount==7);               // back in the same locker
        CHECK(L.g->count(15)==1&&!L.g->hashed(14)&&L.server.stashedItems("bob")==3);};
    L.start(OwnLab::copy,ownOf(mine));L.pump(12);settled();CHECK(L.g->core.ownState()=="done"&&L.server.stashOf("bob")->at(0).confirmed);
    bool said=false,waits=false;for(auto& n:L.g->notices){said=said||n=="You keep your own gear. With you: 2. In your lockers: 1.";waits=waits||n=="Things of yours without a place in this save: 1. F9 gives them to you.";}CHECK(said&&waits);
    // The game went down before it saved: the friend's save as it was taken once more. The same again, nothing twice.
    L.start(OwnLab::copy,ownOf(mine));L.pump(4);L.feed();L.pump(250);settled();CHECK(L.g->core.ownState()=="known");
    // Loaded again in the same session, and later as his own save with everything in it: nothing is made a second time.
    {auto& g=*L.g;g.rs.clear();OwnLab::copy(g);g.loads++;L.pump(4);L.feed();L.pump(250);settled();}
    {auto things=L.g->rs;L.start([](Game&){});for(auto r:things){r.slot=L.g->nextSlot++;L.g->rs.push_back(r);}L.pump(4);L.feed();L.pump(250);settled();}
    // Recycled at the terminal: out of the locker for good.
    {auto& rs=L.g->rs;for(size_t i=0;i<rs.size();++i)if(rs[i].hash==13){rs.erase(rs.begin()+long(i));break;}
     L.pump(250);L.feed();L.pump(250);CHECK(!L.g->hashed(13));
     auto things=L.g->rs;L.start([](Game&){});for(auto r:things){r.slot=L.g->nextSlot++;L.g->rs.push_back(r);}L.pump(4);L.feed();L.pump(250);CHECK(!L.g->hashed(13));}
    // The server did not take that: still not made a second time while he plays.
    {OwnLab R;R.start(OwnLab::copy,ownOf(mine));R.pump(12);auto& rs=R.g->rs;for(size_t i=0;i<rs.size();++i)if(rs[i].hash==13){rs.erase(rs.begin()+long(i));break;}
     size_t said=0;for(int i=0;i<4;++i){auto o=R.g->tick();for(auto& q:o.requests){said+=q.op==Op::Gone;R.g->core.reply(q.tag,403,"{}",R.g->now);}}
     CHECK(said==1);R.pump(250);R.feed();R.pump(250);CHECK(!R.g->hashed(13));}
    // On a facility's own shelf nothing is made for him, nor in a locker instead.
    {OwnLab S;S.start(OwnLab::copy);S.pump(4);auto c=cj("c900","shelf","bob",500,0,0,33);c.insert(1,R"("carrier":"term-205-22",)");S.g->core.feed(200,feedOf({c}),S.g->now);S.pump(250);CHECK(!S.g->hashed(33)&&!act(S.g->actions,Action::Create));
     c=cj("c901","shelf","bob",500,0,0,34);c.insert(1,R"("carrier":"term-205-19",)");S.g->core.feed(200,feedOf({c}),S.g->now);S.pump(250);CHECK(S.in(34,7,205,19));}
    // What waits comes when he asks for it.
    L.g->core.restore();L.pump(2);L.feed();L.pump(6);CHECK(L.g->hashed(14)&&L.g->hashed(21)&&L.in(22,7,201,19)&&L.server.stashedItems("bob")==0);   // what lay in a locker lies in it again
    // He played with what the save has: his own comes to its places too, also without a read of the ledger in between.
    {OwnLab S;S.start(OwnLab::copy,ownOf({mine[0],mine[1],mine[2],mine[3]},"b1",true,"save"));S.pump(12);CHECK(!S.g->hashed(12)&&!S.g->hashed(13)&&S.g->hashed(21)&&S.g->hashed(22));
     S.g->core.restore();S.pump(12);CHECK(S.in(13,7,205,19)&&S.in(13,7,205,19)->amount==7&&S.g->count(13)==1&&S.in(12,1,0,1)&&S.g->count(12)==1&&S.g->hashed(14)&&S.g->hashed(14)->carrier==1);
     bool told=false;for(auto& n:S.g->notices)told=told||n=="Given back to you. With you: 2. In your lockers: 1.";CHECK(told);
     S.feed();S.pump(250);CHECK(S.g->count(13)==1&&S.g->count(12)==1&&S.g->count(14)==1);}
    // Undo: his save of before, with his things in it, and nothing on top.
    {OwnLab U;U.start(OwnLab::copy,ownOf(mine));U.pump(12);OwnThings undo;undo.undo={"b1"};U.start(OwnLab::before,undo);U.pump(4);U.feed();U.pump(250);
     for(uint32_t h:{11u,12u,13u,14u,15u})CHECK(U.g->count(h)==1);
     CHECK(!U.g->hashed(21)&&U.g->core.ownState()=="undone"&&U.server.stashedItems("bob")==0);}
    // The same with a read of the ledger from the moment before the server heard of the undo: his things are not taken for the cases that are over.
    for(int late:{0,1,2}){OwnLab U;U.start(OwnLab::copy,ownOf(mine));U.pump(12);OwnThings undo;undo.undo={"b1"};U.start(OwnLab::before,undo);
     auto lookup=[&](const std::string&,const std::string&,const std::string&){return world::cases::Place{0,0,0,0,226,int64_t(U.g->now/1000),true};};
     const auto before=U.server.read("bob",0,226,0,0,3000,int64_t(U.g->now/1000),lookup,0).dump();
     if(!late)U.g->core.feed(200,before,U.g->now);
     U.pump(late);if(late)U.g->core.feed(200,before,U.g->now);
     U.pump(6);U.feed();U.pump(250);for(uint32_t h:{11u,12u,13u,14u,15u})CHECK(U.g->count(h)==1);}
    // A facility the friend's save does not have: the nearest locker takes it, and the ledger learns where it is.
    {OwnLab N;N.start(OwnLab::copy,ownOf({[]{OwnItem x;x.hash=31;x.life[0]=1;x.where="shelf";x.carrier="term-999-19";return x;}()}));N.pump(4);N.feed();N.pump(12);CHECK(N.in(31,7,205,19));
     bool named=false;const auto saved=N.server.save();for(auto& c:saved.get("records").items())named=named||c.get("carrier").string()=="term-205-19";CHECK(named);}
    // Worn and carried things the friend's save does not have go back to their places; the game's give, which knows cargo only, is not asked.
    const auto worn=[](uint32_t hash,uint8_t slot){OwnItem x;x.hash=hash;x.life[0]=0.7f;x.where="porter";x.slot=slot;return x;};
    const auto holds=[](OwnLab& L,uint32_t hash,const char* where){size_t n=0;const auto saved=L.server.save();for(auto& c:saved.get("records").items())n+=c.get("hash").integer()==hash&&c.get("where").string()==where;return n==1;};
    {OwnLab B;B.start(OwnLab::copy,ownOf({worn(41,15),worn(42,1),worn(43,12)}));B.g->porter={4,5,6};B.g->refuseAdd=true;B.pump(60);
     CHECK(B.in(41,1,0,15)&&B.in(42,1,0,1)&&B.in(43,1,0,12)&&B.in(41,1,0,15)->life[0]==0.7f&&B.g->count(41)==1&&!act(B.g->actions,Action::AddToPorter));
     for(uint32_t h:{41u,42u,43u})CHECK(holds(B,h,"porter"));
     // The game ended before it saved: the save as it was taken once more, and the places on his body are known still.
     B.start(OwnLab::copy,ownOf({worn(41,15),worn(42,1),worn(43,12)}));B.g->refuseAdd=true;B.pump(4);B.feed();B.pump(60);
     CHECK(B.g->core.ownState()=="known"&&B.in(41,1,0,15)&&B.in(42,1,0,1)&&B.in(43,1,0,12)&&B.g->count(41)==1&&!act(B.g->actions,Action::AddToPorter));
     // He plays on, saves, and takes another player's save once more: by now his things are cases of the ledger, and still go back to their places, once.
     B.pump(20);auto later=B.g->core.things();size_t named=0;for(auto& x:later)named+=!x.id.empty();
     CHECK(later.size()==3&&named==3);B.start(OwnLab::copy,ownOf(later,"b2"));B.g->refuseAdd=true;B.pump(4);B.feed();B.pump(60);
     CHECK(B.g->core.ownState()=="done"&&B.in(41,1,0,15)&&B.in(42,1,0,1)&&B.in(43,1,0,12)&&!act(B.g->actions,Action::AddToPorter));for(uint32_t h:{41u,42u,43u})CHECK(B.g->count(h)==1&&holds(B,h,"porter"));}
    // No room at that place: on his back. No room there either: at his feet, and the ledger says so.
    {OwnLab B;B.start(OwnLab::copy,ownOf({worn(41,15)}));B.g->fullPlaces={15};B.pump(60);CHECK(B.in(41,1,0,1)&&B.g->count(41)==1&&holds(B,41,"porter"));}
    {OwnLab B;B.start(OwnLab::copy,ownOf({worn(41,15)}));B.g->fullPlaces={15,1};B.pump(120);const auto* r=B.g->hashed(41);CHECK(r&&mod::cargo::location(*r)==1&&B.g->count(41)==1&&holds(B,41,"ground"));}
    // The game does not take it into the locker: it lies at that facility and the ledger says so.
    {OwnLab F;F.start(OwnLab::copy,ownOf({*of(13)}));F.g->intoPost=false;F.pump(120);const auto* r=F.g->hashed(13);CHECK(r&&mod::cargo::location(*r)==1&&r->position[0]==500);
     bool ground=false;const auto saved=F.server.save();for(auto& c:saved.get("records").items())ground=ground||(c.get("hash").integer()==13&&c.get("where").string()=="ground");CHECK(ground);}
}
static void joinerAsk(){
    auto asked=[](JoinerLab& L){return L.g.core.question().active;};
    // The question: the copy stays and nothing is reported for it while it stands, even a crate set down meanwhile.
    {JoinerLab L("ask");L.pump();L.pump();CHECK(asked(L)&&L.g.core.question().have==3&&L.g.core.question().order==2&&L.g.count(Crate)==1&&L.g.count(Crate+1)==1);
     auto slot=L.g.hashed(Crate)->slot;L.g.set(slot,1,3,0,0);
     auto reqs=L.g.collect(4000);CHECK(!find(reqs,Op::Make)&&asked(L)&&L.server.stashedItems("bob")==0);   // the crate set down meanwhile is not reported either
     // Each answer gives exactly its action. order: both crates go, the weapon stays.
     L.g.core.answer("order");L.pump();L.pump();L.pump();
     CHECK(!asked(L)&&L.g.count(Crate)==1&&L.g.count(Crate+1)==0&&L.g.count(Other)==1&&L.server.stashedItems("bob")==1&&L.server.stashOf("bob")->at(0).confirmed);}   // the crate on the ground is not carried: not in the answer
    {JoinerLab L("ask");L.pump();L.pump();L.g.core.answer("host");L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==0);}
    // merge: only what the ledger has for another player. The ledger holds the first crate for ann.
    {JoinerLab L("ask");world::cases::Store& S=L.server;auto d=json::parse(R"({"op":"make","ref":1,"hash":77,"item":0,"life":[1,0.5],"where":"porter","x":0,"y":0,"z":0,"area":226})");
     auto made=S.say("ann",d,int64_t(L.g.now/1000));CHECK(made.status==200);
     L.pump();L.pump();CHECK(asked(L)&&L.g.core.question().merge==1);L.g.core.answer("merge");L.pump();L.pump();L.pump();CHECK(L.g.count(Crate)==0&&L.g.count(Crate+1)==1&&L.g.count(Other)==1);}
    // A reload during the question asks again and repeats nothing.
    {JoinerLab L("ask");L.pump();L.pump();CHECK(asked(L));L.g.loads++;L.pump();L.pump();
     CHECK(asked(L)&&L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==0);
     L.g.core.answer("order");L.pump();L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==0&&L.server.stashedItems("bob")==2&&L.server.stashOf("bob")->size()==1);}
    // No answer within the timeout: the fallback (host keeps everything, with a notice); order as a fallback puts aside.
    {JoinerLab L("ask");L.pump();L.pump();CHECK(asked(L));L.g.now+=20000;L.pump();CHECK(asked(L));
     L.g.now+=15000;L.pump();L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==1&&L.g.count(Crate+1)==1&&L.server.stashedItems("bob")==0);
     bool told=false;for(auto& n:L.g.notices)told=told||n.find("No answer in time")!=std::string::npos;CHECK(told);}
    {JoinerLab L("ask",JoinerLab::config(),"order");L.pump();L.pump();L.g.now+=40000;L.pump();L.pump();L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==0&&L.g.count(Other)==1&&L.server.stashedItems("bob")==2);}
    // A lost answer to the answer: the answer is sent again, nothing is deleted before it is read.
    {JoinerLab L("ask");L.pump();L.pump();L.g.core.answer("order");auto o=L.g.tick();const Request* h=find(o,Op::Hello);CHECK(h&&h->answer=="order");
     if(h){auto ans=L.server.say("bob",json::parse(body(*h)),int64_t(L.g.now/1000));CHECK(ans.status==200);L.g.core.reply(h->tag,0,"",L.g.now);}
     CHECK(L.g.count(Crate)==1&&asked(L));auto again=L.g.collect(4000);h=find(again,Op::Hello);CHECK(h&&h->answer=="order");
     if(h){auto ans=L.server.say("bob",json::parse(body(*h)),int64_t(L.g.now/1000));L.g.core.reply(h->tag,ans.status,ans.body.dump(),L.g.now);}
     L.g.tick();CHECK(!asked(L)&&L.g.count(Crate)==0&&L.server.stashedItems("bob")==2&&L.server.stashOf("bob")->size()==1);}
    // The player's standing answer (the launcher's joiner_cargo key) is given without a question.
    {Config c=JoinerLab::config();c.prefer="order";JoinerLab L("ask",c);L.pump();L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==0&&L.g.count(Other)==1);}
    {Config c=JoinerLab::config();c.prefer="host";JoinerLab L("ask",c);L.pump();L.pump();CHECK(!asked(L)&&L.g.count(Crate)==1);}
    // Two games of one account: the first answer wins; the other is told and keeps its copy.
    {JoinerLab A("ask");JoinerLab B("ask");B.server=A.server;   // one server, two games
     auto lookup=[&](const std::string&,const std::string&,const std::string&){return A.place();};
     auto step=[&](JoinerLab& L){auto o=L.g.tick();for(auto& q:o.requests){auto ans=A.server.say("bob",json::parse(body(q)),int64_t(L.g.now/1000),lookup);L.g.core.reply(q.tag,ans.status,ans.body.dump(),L.g.now);}};
     step(A);step(A);step(B);step(B);CHECK(asked(A)&&asked(B));
     A.g.core.answer("order");step(A);step(A);step(A);CHECK(A.g.count(Crate)==0&&A.server.stashedItems("bob")==2);
     B.g.core.answer("host");step(B);step(B);CHECK(!asked(B)&&B.g.count(Crate)==1&&B.g.count(Crate+1)==1);
     bool told=false;for(auto& n:B.g.notices)told=told||n.find("other game")!=std::string::npos;CHECK(told);}
    // The question never blocks the rest of the ledger: a case of the feed is still made while it stands.
    {JoinerLab L("ask");L.pump();L.pump();L.g.core.feed(200,feedOf({cj("c5","ground","",30,0,0,9)}),L.g.now);auto o=L.g.tick();CHECK(asked(L)&&act(o.actions,Action::Create)&&act(o.actions,Action::Create)->id=="c5");}
}
// A job's own crates (docs/design/case-ledger.md, "A job's crates"): said at once wherever they lie, shown only to those in the run,
// and gone from every game with the run. Two or three games against the real server's ledger.
struct JobLab {
    world::cases::Store server; std::vector<Game*> games; std::vector<uint64_t> versions; int64_t sec() const {return int64_t(games[0]->now/1000);}
    world::cases::Lookup lookup(){return [this](const std::string& who,const std::string& where,const std::string&){world::cases::Place p;if(where!="porter")return p;
        for(auto* g:games)if(g->me==who){p.x=g->porter[0];p.y=g->porter[1];p.z=g->porter[2];p.area=g->area;p.seen=sec();p.known=true;}return p;};}
    void step(){for(size_t i=0;i<games.size();++i){auto& g=*games[i];auto o=g.tick(250);
        for(auto& q:o.requests){auto a=server.say(g.me,json::parse(body(q)),sec(),lookup());g.core.reply(q.tag,a.status,a.body.dump(),g.now);}
        server.playing(g.me,g.job,g.start,sec());auto f=server.read(g.me,versions[i],g.area,g.porter[0],g.porter[2],1500,sec(),lookup());versions[i]=uint64_t(f.get("version").integer());
        if(g.job){f.set("job",int64_t(g.job));f.set("made",server.madeOf(g.job));}   // (as World::casesRead says it)
        auto fed=parseFeed(f.dump());fed.turn=g.turn;g.core.feed(fed,g.now);}}
    void run(int n){for(int i=0;i<n;++i)step();}
    void add(Game& g){games.push_back(&g);versions.push_back(0);g.add(1,0,1,0,0,0);g.add(2,0,1,0,0,0);g.add(3,0,1,0,0,0);g.add(4,0,1,0,0,0);g.applyActions=true;}
};
static void jobCrates(){
    {   JobLab L;Game a("ann"),b("bob"),c("cee");L.add(a);L.add(b);L.add(c);L.run(4);
        a.job=b.job=7;b.porter={30,0,0};c.porter={30,0,3};
        std::vector<uint64_t> slots;for(double x:{60.,75.,90.})slots.push_back(a.add(Crate,7,1,x,0,0));
        {uint32_t n=0;for(auto s:slots)a.crates[s]=++n;}const auto own=a.add(Other,7,1,60,0,5);L.run(12);   // nobody has been near one of them
        CHECK(L.server.size()==3&&b.count(Crate)==3&&c.count(Crate)==0&&b.count(Other)==0);      // his friend has all three, who is not in the run none; another thing lying there is his own as before
        for(auto s:slots)CHECK(!a.core.caseOf(s).empty()&&L.server.find(a.core.caseOf(s))->job==7);
        // The friend takes one: it leaves the maker's game. He is out of the run first (a race): the friend keeps what he has, and the rest still lies there.
        const Record* one=nullptr;for(auto& r:b.rs)if(r.hash==Crate&&r.position[0]==60)one=&r;CHECK(one);const auto slot=one?one->slot:0;
        b.porter={60,0,0};b.set(slot,2,100,100,20);L.run(4);CHECK(a.count(Crate)==2&&L.server.find(a.core.caseOf(slots[1]))->where=="ground");
        const auto id=b.core.caseOf(slot),lies=a.core.caseOf(slots[2]);CHECK(L.server.find(id)->where=="porter"&&L.server.find(id)->holder=="bob");
        a.job=0;a.rs.erase(std::remove_if(a.rs.begin(),a.rs.end(),[](const Record& r){return r.hash==Crate;}),a.rs.end());a.crates.clear();a.porter={76,0,0};   // his game takes away what it made, right beside him
        L.run(60);CHECK(a.count(Crate)==0&&b.count(Crate)==3&&L.server.find(id)->holder=="bob"&&L.server.find(lies)->where=="ground");
        // The friend sets it down, and is out of it too: everything goes, in every game and at the server.
        b.job=0;L.run(8);CHECK(b.count(Crate)==0&&a.count(Crate)==0&&c.count(Crate)==0&&L.server.find(id)->where=="gone"&&L.server.find(lies)->where=="gone");
        CHECK(a.rec(own)&&a.count(Other)==1);
        for(auto* g:{&a,&b,&c})for(auto& n:g->notices)CHECK(n.empty());}
    // He leaves the run with one on his back while his friend goes on: it lies where he stood, for the friend, and is out of his own game.
    {   JobLab L;Game a("ann"),b("bob");L.add(a);L.add(b);L.run(4);a.job=b.job=7;const auto s=a.add(Crate,7,1,20,0,0);a.crates={{s,1}};L.run(12);CHECK(b.count(Crate)==1);
        Record* r=b.hashed(Crate);const auto slot=r?r->slot:0;b.porter={20,0,0};b.set(slot,2,100,100,20);L.run(4);b.porter={35,0,0};L.run(4);const auto id=b.core.caseOf(slot);
        b.job=0;L.run(8);CHECK(b.count(Crate)==0&&L.server.find(id)->where=="ground"&&std::fabs(L.server.find(id)->at.x-35)<.1&&a.count(Crate)==1&&a.hashed(Crate)->position[0]==35);}
    // A load in the middle of it (he died, say): what he has on his back is that crate, and stays. A game that starts again is in no run: what
    // its save has on his back stays too, for it may be his own.
    {   JobLab L;Game a("ann"),b("bob");L.add(a);L.add(b);L.run(4);a.job=b.job=7;const auto s=a.add(Crate,7,1,20,0,0);a.crates={{s,1}};L.run(12);
        Record* r=b.hashed(Crate);const auto slot=r?r->slot:0;b.porter={20,0,0};b.set(slot,2,100,100,20);L.run(4);const auto id=b.core.caseOf(slot);CHECK(!id.empty());
        ++b.loads;L.run(8);CHECK(b.core.caseOf(slot)==id&&L.server.find(id)->holder=="bob"&&b.count(Crate)==1);
        b.job=0;++b.loads;L.run(8);CHECK(b.count(Crate)==1&&b.core.caseOf(slot).empty()&&L.server.find(id)->where=="ground"&&a.count(Crate)==1);}
    // With the run over and the crates still in his game for a moment, nothing is said of them: they are taken away, not left to everybody.
    {   JobLab L;Game a("ann");L.add(a);L.run(4);const auto s=a.add(Crate,7,1,5,0,0);a.crates={{s,1}};L.run(20);CHECK(L.server.size()==0);
        a.menu=Menu::Open;a.set(s,2,100,100,20);a.rec(s)->carrier=mod::cargo::CarrierPlayer;L.run(2);a.rec(s)->carrier=mod::cargo::CarrierGround;L.run(6);CHECK(L.server.size()==0);}
    // Put down through the cargo menu it is that run's all the same.
    {   JobLab L;Game a("ann");L.add(a);L.run(4);a.job=9;const auto s=a.add(Crate,7,2,100,100,20);a.crates={{s,1}};L.run(4);a.menu=Menu::Open;L.run(2);a.rec(s)->carrier=mod::cargo::CarrierGround;L.run(6);
        CHECK(L.server.size()==1&&!a.core.caseOf(s).empty()&&L.server.find(a.core.caseOf(s))->job==9&&L.server.find(a.core.caseOf(s))->crate==1);}
    // Something of his own that lies where a stranger's crate does is not taken for it.
    {   JobLab L;Game a("ann"),b("bob");L.add(a);L.add(b);L.run(4);a.job=7;const auto s=a.add(Crate,7,1,2,0,0);a.crates={{s,1}};L.run(12);CHECK(L.server.size()==1);
        const auto mine=b.add(Crate,7,1,2,0,.1);L.run(4);CHECK(b.core.caseOf(mine)!=a.core.caseOf(s)&&b.rec(mine));}
    Request q;q.op=Op::Make;q.ref=5;q.hash=3;q.where="ground";CHECK(body(q).find("job")==std::string::npos);q.job=0xfffffffeu;CHECK(field(body(q),"job")=="4294967294"&&body(q).find("crate")==std::string::npos&&body(q).find("start")==std::string::npos);
    q.crate=12;q.start=1766712345678;CHECK(field(body(q),"crate")=="12"&&field(body(q),"start")=="1766712345678");
    q=Request{};q.op=Op::Hello;q.job=7;q.start=99;CHECK(field(body(q),"start")=="99");q.job=0;CHECK(body(q).find("start")==std::string::npos);
}
// Each of a job's crates has a number: whoever is near its place first makes it, and every game knows of each where it is, or that it has not
// been made yet. A second one made at the same time is that one, or goes.
static std::string crate(const std::string& c,unsigned number,unsigned job=7){return c.substr(0,c.size()-1)+R"(,"job":)"+std::to_string(job)+R"(,"crate":)"+std::to_string(number)+"}";}
static Feed runFeed(const std::vector<std::string>& cases,const std::string& made,uint64_t turn=1,unsigned job=7){
    auto t=feedOf(cases);t=t.substr(0,t.size()-1)+R"(,"job":)"+std::to_string(job)+R"(,"made":[)"+made+"]}";auto f=parseFeed(t);f.turn=turn;return f;}
static std::string crateGone(){return R"({"format":1,"code":"crate-gone","reason":"crate-gone"})";}
static void crateNumbers(){
    using Is=Core::CrateNow;
    // Somebody other than the one who began the job is the first at a far crate: he makes it, the other knows of it, and nobody makes it again.
    {   JobLab L;Game a("ann"),b("bob");L.add(a);L.add(b);L.run(4);a.job=b.job=7;a.start=1000;b.porter={2000,0,0};L.run(4);
        CHECK(a.core.runKnown()&&b.core.runKnown()&&a.core.crates().empty()&&b.core.crates().empty());
        const auto far=b.add(Crate,7,1,2010,0,0);b.crates={{far,2}};L.run(12);
        CHECK(L.server.size()==1&&a.count(Crate)==0);const auto known=a.core.crates();CHECK(known.size()==1&&known.count(2)&&known.at(2).is==Is::Lies&&known.at(2).at[0]==2010&&!known.at(2).slot);
        // He takes it up, brings it to the other, sets it down: the same one all the way.
        b.set(far,2,100,100,20);L.run(4);CHECK(a.core.crates().at(2).is==Is::Others&&b.core.crates().at(2).is==Is::Mine&&b.core.crates().at(2).slot==far);
        b.porter={5,0,0};L.run(2);b.set(far,1,6,0,0);L.run(30);CHECK(L.server.size()==1&&a.count(Crate)==1&&a.core.crates().at(2).is==Is::Lies&&a.core.crates().at(2).at[0]==6&&a.core.crates().at(2).slot);
        // Used up with nobody to make it again: gone, for everybody, and it stays that.
        b.rs.erase(std::remove_if(b.rs.begin(),b.rs.end(),[](const Record& r){return r.hash==Crate;}),b.rs.end());L.run(6);CHECK(a.core.crates().at(2).is==Is::Gone&&b.core.crates().at(2).is==Is::Gone&&a.count(Crate)==0);
        const auto again=a.add(Crate,7,1,2010,0,0);a.crates={{again,2}};L.run(12);CHECK(!a.rec(again)&&L.server.size()==1);
        // The same job begun again by the same player has the same number: none of its crates has been made.
        a.start=2000;a.turn=b.turn=2;a.crates.clear();b.crates.clear();a.tick();CHECK(!a.core.runKnown());L.run(4);CHECK(a.core.runKnown()&&a.core.crates().empty()&&b.core.crates().empty());
        const auto fresh=a.add(Crate,7,1,8,0,0);a.crates={{fresh,2}};L.run(12);CHECK(a.rec(fresh)&&!a.core.caseOf(fresh).empty()&&b.count(Crate)==1);}
    // Two make the same one in the same moment: one case, one crate in each game.
    {   JobLab L;Game a("ann"),b("bob");L.add(a);L.add(b);L.run(4);a.job=b.job=7;b.porter={2,0,2};
        const auto s=a.add(Crate,7,1,5,0,0),t=b.add(Crate,7,1,5,.2,.1);a.crates={{s,1}};b.crates={{t,1}};L.run(30);
        CHECK(L.server.size()==1&&a.count(Crate)==1&&b.count(Crate)==1&&!a.core.caseOf(s).empty()&&a.core.caseOf(s)==b.core.caseOf(t));}
    // What the answer to a make says: it had been made before. Lying in the same place it is that one, elsewhere or gone this one goes.
    for(int k=0;k<4;++k){Game g("me");boot(g);g.job=7;g.start=5;const auto s=g.add(Crate,7,1,3,0,0);g.crates={{s,4}};
        const auto said=g.collect(2000);const Request* m=find(said,Op::Make);CHECK(m&&m->crate==4&&m->job==7&&m->start==5&&m->where=="ground"&&m->ref);if(!m)continue;
        if(k==0)g.core.reply(m->tag,200,existingOf(crate(cj("c9","ground","",3.4,0,0),4)),g.now);
        else if(k==1)g.core.reply(m->tag,200,existingOf(crate(cj("c9","porter","bob",3,0,0),4)),g.now);
        else if(k==2)g.core.reply(m->tag,200,existingOf(crate(cj("c9","ground","",40,0,0),4)),g.now);
        else g.core.reply(m->tag,409,crateGone(),g.now);
        g.run(300);if(k==0)CHECK(g.rec(s)&&g.core.caseOf(s)=="c9");else CHECK(!g.rec(s));
        CHECK(g.count(Crate)==(k==0||k==2?1u:0u)&&g.notices.empty());if(k==2)CHECK(g.hashed(Crate)->position[0]==40);}
    // One he has taken up before it was the ledger's is said to be with him at once: nobody makes it a second time. So is one on his vehicle.
    for(const uint8_t carrier:{uint8_t(mod::cargo::CarrierPlayer),uint8_t(3)}){Game g("me");boot(g);g.job=7;g.porter={9,0,0};const auto s=g.add(Crate,7,2,100,100,20);g.rec(s)->carrier=carrier;g.crates={{s,3}};auto o=g.tick();const Request* m=find(o,Op::Make);
        CHECK(m&&m->where=="porter"&&m->crate==3&&m->at[0]==9);if(!m)continue;
        g.core.reply(m->tag,200,okOf(crate(cj("c3","porter","me",9,0,0),3)),g.now);o=g.tick();const Request* p=find(o,Op::Put);CHECK((carrier==3)==(p&&p->where=="vehicle"));CHECK(g.core.crates().at(3).is==Is::Mine);}
    // While this game waits for one it has asked its own game for, the ledger's of that number is not made beside it: the one that comes is it.
    {   Game g("me");boot(g);g.job=7;g.coming={6};g.tick();g.core.feed(runFeed({crate(cj("c6","ground","",7,0,0),6)},"6"),g.now);auto o=g.tick();CHECK(!has(o,Action::Create));
        const auto s=g.add(Crate,7,1,7.2,0,0);g.crates={{s,6}};g.coming.clear();g.run(400);CHECK(g.count(Crate)==1&&g.core.caseOf(s)=="c6");
        g.job=7;g.core.feed(runFeed({crate(cj("c8","ground","",9,0,0),8)},"6,8"),g.now);o=g.tick();CHECK(has(o,Action::Create));}   // (one it has not asked for is made as ever)
    // A crate at the place of another is only ever taken for its own number.
    {   Game g("me");boot(g);g.job=7;g.applyActions=false;const auto s=g.add(Crate,7,1,7,0,0);g.crates={{s,1}};g.core.feed(runFeed({crate(cj("c2","ground","",7,0,0),2)},"2"),g.now);const auto said=g.collect(2000);
        CHECK(g.core.caseOf(s).empty()&&find(said,Op::Make)&&find(said,Op::Make)->crate==1);}
    // What the server has said of a run counts for that run only.
    {   Game g("me");boot(g);g.job=7;g.tick();CHECK(!g.core.runKnown());g.core.feed(runFeed({crate(cj("c1","mule","ab",1,0,0),1),crate(cj("c2","shelf","me",1,0,0),2),crate(cj("c3","post","",50,0,0),3),crate(cj("c4","vehicle","bob",1,0,0),4)},"1,2,3,4,5"),g.now);g.tick();
        const auto now=g.core.crates();CHECK(g.core.runKnown()&&now.size()==5&&now.at(1).is==Is::Mule&&now.at(2).is==Is::Mine&&now.at(3).is==Is::Lies&&now.at(4).is==Is::Others&&now.at(5).is==Is::Gone);
        g.turn=2;g.tick();CHECK(!g.core.runKnown()&&!g.core.crates().count(5));g.core.feed(runFeed({},"",1),g.now);g.tick();CHECK(!g.core.runKnown());g.core.feed(runFeed({},"",2),g.now);g.tick();CHECK(g.core.runKnown());
        g.job=8;g.tick();CHECK(!g.core.runKnown()&&g.core.crates().empty());}
    {const auto f=parseFeed(R"({"format":1,"version":3,"job":77,"made":[3,0,"x",70000,9],"cases":[],"removed":[]})");CHECK(f.runSaid&&f.run==77&&f.made==std::set<uint32_t>({3,9})&&!parseFeed(feedOf({})).runSaid);}
}
// A MULE took a job's crate, and its group was beaten in another game: the game that ran it takes the group away, crate and all (live
// ps44: the job was never to be finished). It lies where the MULE was last, in every game of the run, and the MULE that is still there keeps it.
static void jobStrays(){
    const std::string uuid="0123456789abcdef0123456789abcdef";
    auto stolen=[&](JobLab& L,Game& a,Game& b){L.add(a);L.add(b);L.run(4);a.job=b.job=7;b.porter={10,0,0};const auto s=a.add(Crate,7,1,20,0,0);a.crates={{s,1}};L.run(12);
        const auto id=a.core.caseOf(s);CHECK(!id.empty()&&b.count(Crate)==1);a.mules={{uuid,{24,0,0}}};
        a.set(s,2,24,0,0);auto* r=a.rec(s);r->type=0;r->carrier=8;r->mule=uuid;r->muleAuthority=true;L.run(8);
        CHECK(L.server.find(id)->where=="mule"&&L.server.find(id)->custodian=="ann"&&b.count(Crate)==0);return id;};
    auto away=[&](Game& a){a.rs.erase(std::remove_if(a.rs.begin(),a.rs.end(),[](const Record& r){return r.hash==Crate;}),a.rs.end());};
    {   JobLab L;Game a("ann"),b("bob");const auto id=stolen(L,a,b);
        away(a);a.mules.clear();L.run(16);CHECK(L.server.find(id)->where=="mule");      // not at once: it may only be on its way from one hand to another
        L.run(20);const auto* c=L.server.find(id);CHECK(c->where=="ground"&&std::fabs(c->at.x-24)<.1);
        CHECK(a.count(Crate)==1&&b.count(Crate)==1&&a.core.crates().at(1).is==Core::CrateNow::Lies&&b.core.crates().at(1).is==Core::CrateNow::Lies);}
    {   JobLab L;Game a("ann"),b("bob");const auto id=stolen(L,a,b);away(a);L.run(60);CHECK(L.server.find(id)->where=="mule");}   // the MULE is there: it keeps it
    // Whose game ran that MULE is out of the run by then: it lies there for the others.
    {   JobLab L;Game a("ann"),b("bob"),c("cee");L.add(c);c.job=7;c.porter={12,0,3};const auto id=stolen(L,a,b);away(a);a.mules.clear();a.job=0;
        L.run(3);CHECK(L.server.find(id)->where=="ground");L.run(60);CHECK(L.server.find(id)->where=="ground"&&b.count(Crate)==1&&c.count(Crate)==1);}
}
int main(){ownThings();jobCrates();jobStrays();crateNumbers();joinerAsk();joinerAside();askedFor();ownGround();lyingInSave();carriedInSave();fetchedSecond();joinerMarker();muleFix();muleFixOne();mapCargo();muleCargo();muleGround();postCarrier();mulePost();postHello();muleHome();muleTruckTheft();ownTruckAfterMule();muleCustody();answerLines();storagePlaces();makeRefs();
    answers();bodies();amounts();initialAmounts();lifeAuthority();groundWear();
    rowGroundNothing();rowGroundElsewhere();rowPorterNothing();rowOthers();rowSetDown();vanishing();carriedPutDown();
    reserving();pickup();menuDrop();menuEvent();loser();race();startAndLoad();loading();life();giving();givingRefused();takeRefusedBacksOff();groundCopyMovedByGame();
    storyBodies();storyTake();storyMapping();storyDown();arrivalAfterHandin();storyDeliver();storyHello();storyHelloStaleFeed();storyVanish();diagnostics();helloBounded();worldCargo();lifeUndone();
    if(failures){std::fprintf(stderr,"%u caseledger oracle failures\n",failures);return 1;}
    std::puts("caseledger oracles passed");return 0;
}
