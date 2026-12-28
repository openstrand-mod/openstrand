// The group story state (storystate.h): golden documents for the scenarios a display must show, the blockers and options
// each one derives, deadlines counted from when a question was asked, the replay frames, and the server's endpoint
// (visibility by the dashboard rule, revisions). No game, no sockets.
// STORYSTATE_WRITE=1 ./build/storystate-test writes the goldens (world/testdata/storystate/*.json) instead of comparing.
#include "storystate.h"
#include "front.h"
#include "identity.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include "../common/test_support.h"
using namespace world::storystate;
namespace id=world::identity;
static unsigned counter=0;
constexpr uint64_t Now=1000000;            // the producer's clock (ms)
constexpr int64_t At=1800000000000;        // its wall clock at the read (ms)
constexpr int64_t Ann=11,Bob=22,Cy=33;     // parties
constexpr uint64_t M=1000;                 // the order (static mission id)

static std::string folder(){
    std::string f=__FILE__;auto slash=f.find_last_of('/');
    return (slash==std::string::npos?std::string("."):f.substr(0,slash))+"/testdata/storystate";
}
// Two-space indented JSON, the goldens' form (their meaning is the compact dump).
static void pretty(const json::Value& v,std::string& out,int depth){
    auto pad=[&](int d){out+='\n';out.append(size_t(d)*2,' ');};
    if(v.isObject()&&!v.members().empty()){out+='{';bool first=true;
        for(auto& [k,x]:v.members()){if(!first)out+=',';first=false;pad(depth+1);out+=json::Value(k).dump()+": ";pretty(x,out,depth+1);}
        pad(depth);out+='}';return;}
    if(v.isArray()&&!v.items().empty()){bool flat=true;for(auto& x:v.items())flat=flat&&!x.isObject()&&!x.isArray();
        if(flat){out+=v.dump();return;}
        out+='[';bool first=true;for(auto& x:v.items()){if(!first)out+=',';first=false;pad(depth+1);pretty(x,out,depth+1);}pad(depth);out+=']';return;}
    out+=v.dump();
}
static Inputs base(){
    Inputs in;in.source="mod";in.epoch="e1";in.now=Now;in.me=Ann;in.local=true;
    in.rules.cases="on";in.rules.finish="each";in.rules.early="allow";in.rules.save="on";in.rules.cutscene="majority";in.rules.known=true;in.rules.readAt=Now-4000;
    in.players={{Ann,"Ann",true},{Bob,"Bob",false},{Cy,"Cy",false}};
    return in;
}
static Local order(unsigned units=3,int saying=1){Local l;l.mission=M;l.kind=0;l.units=units;l.shared=units>=2;l.destKnown=true;l.saying=saying;return l;}
static Heard heard(int64_t party,int value,uint64_t ageMs=2000){Heard h;h.mission=M;h.party=party;h.value=value;h.at=Now;h.ageMs=ageMs;return h;}
static Unit unit(int n,const std::string& where,const std::string& holder="",const std::string& by=""){
    Unit u;u.id="u"+std::to_string(M)+"."+std::to_string(n);u.mission=M;u.unit=n;u.where=where;u.holder=holder;u.by=by;u.changed=Now-12000;
    u.holderName=holder.empty()?"":holder.substr(7);u.byName=by.empty()?"":by.substr(7);return u;}
// Player ids whose party is the one the units name (partyOf): the scenarios use their parties for Ann, Bob and Cy.
static std::string ann="player_Ann",bob="player_Bob",cy="player_Cy";
static Inputs withIds(Inputs in){
    const int64_t a=partyOf(ann),b=partyOf(bob),c=partyOf(cy);
    auto fix=[&](int64_t& p){p=p==Ann?a:p==Bob?b:p==Cy?c:p;};
    fix(in.me);for(auto& p:in.players)fix(p.party);for(auto& h:in.heard)fix(h.party);for(auto& x:in.asks)fix(x.party);
    for(auto& v:in.votes){fix(v.voter);fix(v.to);}for(auto& c:in.cutscenes)for(auto& v:c.voters)fix(v);
    return in;
}
static int64_t P(int64_t p){return p==Ann?partyOf(ann):p==Bob?partyOf(bob):p==Cy?partyOf(cy):p;}

struct Scenario {const char* name;std::function<Inputs()> make;std::function<void(const State&,const json::Value&)> check;};
static bool has(const State& s,const std::string& code,uint64_t mission=0){for(auto& b:s.blockers)if(b.code==code&&(!mission||b.mission==mission))return true;return false;}
static const Blocker* blocker(const State& s,const std::string& code){for(auto& b:s.blockers)if(b.code==code)return &b;return nullptr;}
static const Option* option(const State& s,const std::string& id){for(auto& o:s.options)if(o.id==id)return &o;return nullptr;}
static const json::Value& first(const json::Value& list,const std::string& key,const std::string& value){
    static const json::Value none;for(auto& x:list.items())if(x.get(key).string()==value)return x;return none;}

static std::vector<Scenario> scenarios(){
    std::vector<Scenario> all;
    all.push_back({"solo_no_order",[]{auto in=base();in.players={{Ann,"Ann",true}};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(s.orders.empty()&&s.blockers.empty()&&s.options.empty()&&s.decisions.empty());CHECK(d.get("me").integer()==P(Ann));}});
    // Ann and Bob on one order (each): unit 0 on Ann's back, 1 on Bob's, 2 on the ground, 3 delivered by Bob. Ann's own
    // announcement read back from the server is not a second Ann.
    all.push_back({"shared_order_each",[]{auto in=base();in.orders={order(4)};in.heard={heard(Bob,1),heard(Ann,1)};in.heard[1].own=true;
            in.units={unit(0,"porter",ann),unit(1,"porter",bob),unit(2,"ground"),unit(3,"delivered","",bob)};return withIds(in);},
        [](const State& s,const json::Value& d){
            CHECK(s.orders.size()==1&&s.orders[0].participants.size()==2);   // MUTANT_STORYSTATE_OWN_TWICE: three
            CHECK(s.orders[0].missing==std::vector<int>({1,2}));               // MUTANT_STORYSTATE_DELIVERED_BY_OTHERS: 3 missing too
            CHECK(s.orders[0].pickUp==std::vector<int>({3}));                  // MUTANT_STORYSTATE_PICK_UP: Bob's copy went with him, hers is on the floor
            auto* h=blocker(s,"other_porter_holds_case");CHECK(h&&h->units==std::vector<int>({1})&&h->players==std::vector<int64_t>({P(Bob)}));
            CHECK(option(s,"finish_now")&&option(s,"finish_now")->missing==2);
            auto& o=d.get("orders").items().at(0);CHECK(o.get("cases").items().at(1).get("holder_name").string()=="Bob"&&o.get("cases").items().at(3).get("delivered_by_name").string()=="Bob");
            CHECK(o.get("participants").items().at(0).get("you").boolean());}});
    // The order text: this game's own reader (Local) and the same text another game reported in its announcement (Heard).
    all.push_back({"named_order",[]{auto in=base();auto l=order(3);l.number=414;l.category=0;l.name="Smart Drug Delivery";
            in.orders={l};in.heard={heard(Bob,1)};return withIds(in);},
        [](const State& s,const json::Value& d){
            CHECK(s.orders.size()==1&&s.orders[0].number==414&&s.orders[0].category=="main"&&s.orders[0].name=="Smart Drug Delivery");
            auto& o=d.get("orders").items().at(0);
            CHECK(o.get("number").integer()==414&&o.get("category").string()=="main"&&o.get("name").string()=="Smart Drug Delivery");}});
    all.push_back({"named_order_reported",[]{auto in=base();in.source="server";in.local=false;in.me=0;in.rules.finish="players";in.rules.early="players";
            auto h=heard(Ann,1);h.number=414;h.category="main";h.name="Smart Drug Delivery";in.heard={h};return withIds(in);},
        [](const State& s,const json::Value& d){
            CHECK(s.orders.size()==1&&s.orders[0].number==414&&s.orders[0].category=="main"&&s.orders[0].name=="Smart Drug Delivery");
            auto& o=d.get("orders").items().at(0);
            CHECK(o.get("number").integer()==414&&o.get("category").string()=="main"&&o.get("name").string()=="Smart Drug Delivery");}});
    // together: Ann and Cy at the destination, Bob under way.
    all.push_back({"together_waiting",[]{auto in=base();in.rules.finish="together";in.orders={order(3,2)};in.heard={heard(Bob,1),heard(Cy,2)};return withIds(in);},
        [](const State& s,const json::Value&){auto* w=blocker(s,"waiting_for_players");
            CHECK(w&&w->ready==2&&w->of==3&&w->players==std::vector<int64_t>({P(Bob)}));CHECK(option(s,"wait_for_ready")&&!option(s,"go_to_destination"));CHECK(!has(s,"not_at_destination"));}});
    all.push_back({"together_not_there",[]{auto in=base();in.rules.finish="together";in.orders={order(3,1)};in.heard={heard(Bob,2)};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(has(s,"not_at_destination",M)&&has(s,"waiting_for_players",M));CHECK(option(s,"go_to_destination")&&option(s,"go_to_destination")->enabled);}});
    all.push_back({"together_everyone_here",[]{auto in=base();in.rules.finish="together";auto o=order(3,2);o.latched=true;in.orders={o};in.heard={heard(Bob,2)};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(!has(s,"waiting_for_players")&&!option(s,"wait_for_ready"));CHECK(d.get("orders").items().at(0).get("ready").get("latched").boolean());}});
    // together with nobody else on the order behaves as each: nothing to wait for.
    all.push_back({"together_alone",[]{auto in=base();in.rules.finish="together";in.orders={order(3,1)};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(!has(s,"waiting_for_players")&&!has(s,"not_at_destination"));}});   // MUTANT_STORYSTATE_TOGETHER_ALONE
    // ask: Ann asked 18 s ago (two cases missing); Bob agreed, Cy has not answered.
    all.push_back({"early_ask_mine",[]{auto in=base();in.rules.early="ask";in.orders={order(3)};in.heard={heard(Bob,1),heard(Cy,1)};
            Ask a;a.mission=M;a.party=Ann;a.nonce=5;a.units={1,2};a.at=Now-8000;a.ageMs=10000;a.own=true;in.asks={a};in.votes={{M,Bob,5,Ann}};return withIds(in);},
        [](const State& s,const json::Value& d){
            CHECK(s.decisions.size()==1&&s.decisions[0].mine=="asker");
            auto& x=d.get("decisions").items().at(0);CHECK(x.get("deadline_s").integer()==42&&x.get("started_age_s").integer()==18);   // MUTANT_STORYSTATE_DEADLINE: 52
            CHECK(x.get("agreed").integer()==1&&x.get("of").integer()==2);
            CHECK(first(x.get("votes"),"name","Bob").get("answer").string()=="yes"&&first(x.get("votes"),"name","Cy").get("answer").string()=="pending");
            CHECK(!option(s,"answer_yes"));   // MUTANT_STORYSTATE_ANSWER_OWN
            CHECK(option(s,"finish_early_ask")&&!option(s,"finish_early_ask")->enabled&&option(s,"finish_early_ask")->why=="asking");
            CHECK(has(s,"decision_open",M)&&has(s,"missing_units",M));}});
    all.push_back({"early_question_to_me",[]{auto in=base();in.rules.early="ask";in.orders={order(3)};in.heard={heard(Bob,1)};
            Ask a;a.mission=M;a.party=Bob;a.nonce=9;a.units={0};a.at=Now;a.ageMs=10000;a.name="Bob";in.asks={a};return withIds(in);},
        [](const State& s,const json::Value& d){auto* o=option(s,"answer_yes");CHECK(o&&o->enabled&&o->input=="F10 hold 1 s"&&o->decision==0);
            CHECK(d.get("decisions").items().at(0).get("mine").string()=="can_answer"&&d.get("decisions").items().at(0).get("deadline_s").integer()==50);}});
    all.push_back({"early_answered",[]{auto in=base();in.rules.early="ask";in.orders={order(3)};in.heard={heard(Bob,1)};
            Ask a;a.mission=M;a.party=Bob;a.nonce=9;a.units={0};a.at=Now;a.ageMs=10000;a.name="Bob";in.asks={a};in.votes={{M,Ann,9,Bob}};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(!option(s,"answer_yes"));CHECK(s.decisions.at(0).mine=="answered");}});   // MUTANT_STORYSTATE_ANSWERED
    all.push_back({"early_declined",[]{auto in=base();in.rules.early="ask";in.orders={order(3)};in.heard={heard(Bob,1)};
            Ask a;a.mission=M;a.party=Bob;a.nonce=9;a.units={0};a.at=Now;a.ageMs=10000;a.name="Bob";in.asks={a};in.votes={{M,Ann,9,Bob,true}};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(s.decisions.at(0).mine=="answered"&&s.decisions.at(0).declined==std::vector<int64_t>{P(Ann)});   // MUTANT_STORYSTATE_DECLINE
            CHECK(!option(s,"answer_yes"));bool no=false;for(auto& v:d.get("decisions").items().at(0).get("votes").items())no=no||v.get("answer").string()=="no";CHECK(no);
            CHECK(d.get("decisions").items().at(0).get("agreed").integer()==0);}});
    all.push_back({"early_permit",[]{auto in=base();in.rules.early="ask";in.orders={order(3)};in.heard={heard(Bob,1)};in.permits={{M,Now+100000}};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(option(s,"confirm_again")&&!option(s,"finish_early_ask"));
            CHECK(d.get("decisions").items().at(0).get("deadline_s").integer()==100);}});
    all.push_back({"early_all_rule",[]{auto in=base();in.rules.early="all";in.orders={order(3)};in.heard={heard(Bob,1)};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(option(s,"partial_delivery")&&option(s,"partial_delivery")->missing==3&&!option(s,"finish_now"));}});
    all.push_back({"cutscene_majority",[]{auto in=base();Cutscene c;c.key=123456789;c.rule="majority";c.total=3;c.required=2;c.voters={Bob};c.mineIn=true;c.deadline=Now+37000;in.cutscenes={c};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(has(s,"cutscene")&&option(s,"skip_cutscene_vote")&&option(s,"skip_cutscene_vote")->enabled&&option(s,"skip_alone"));
            auto& x=d.get("decisions").items().at(0);CHECK(x.get("votes").integer()==1&&x.get("required").integer()==2&&x.get("deadline_s").integer()==37);}});
    // The hand-in card's scenarios (mod/storycards.h): ask rule with five cases (two on Ann's back, one on Bob's, one on the ground, one
    // Cy delivered), and Ann alone on an order.
    all.push_back({"terminal_ask",[]{auto in=base();in.rules.early="ask";in.orders={order(5)};in.orders[0].collected={4};in.heard={heard(Bob,1),heard(Cy,1)};   // Cy's case: Ann picked her copy up
            in.units={unit(0,"porter",ann),unit(1,"porter",ann),unit(2,"porter",bob),unit(3,"ground"),unit(4,"delivered","",cy)};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(s.orders.at(0).pickUp.empty());CHECK(s.orders.at(0).missing==std::vector<int>({2,3}));CHECK(option(s,"finish_early_ask")&&option(s,"finish_early_ask")->missing==2);}});
    // Bob handed everything in: Ann has one of her two copies on her back, the other lies at the terminal (live gs28: the card said nothing was missing).
    all.push_back({"terminal_pick_up",[]{auto in=base();in.orders={order(2)};in.orders[0].collected={0};in.heard={heard(Bob,1)};
            in.units={unit(0,"delivered","",bob),unit(1,"delivered","",bob)};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(s.orders.at(0).missing.empty()&&s.orders.at(0).pickUp==std::vector<int>({1}));
            CHECK(d.get("orders").items().at(0).get("units").get("pick_up").dump()=="[1]"&&d.get("orders").items().at(0).get("by_itself").isNull());
            auto in=base();in.orders={order(2)};in.orders[0].byItself=true;in.units={unit(0,"delivered","",bob),unit(1,"delivered","",bob)};   // one hand-in for everyone
            CHECK(document(build(in),Now,At).get("orders").items().at(0).get("by_itself").boolean());}});
    all.push_back({"terminal_alone",[]{auto in=base();in.orders={order(2)};in.units={unit(0,"porter",ann),unit(1,"ground")};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(s.orders.at(0).participants.size()==1&&s.orders.at(0).missing==std::vector<int>({1}));}});
    all.push_back({"terminal_all_rule",[]{auto in=base();in.rules.early="all";in.orders={order(3)};in.heard={heard(Bob,1)};
            in.units={unit(0,"porter",ann),unit(1,"porter",bob),unit(2,"ground")};return withIds(in);},
        [](const State& s,const json::Value&){CHECK(option(s,"partial_delivery")&&option(s,"partial_delivery")->missing==2);}});
    // The vote card's scenarios: Ann and Bob voted (Ann's clock 38 s), the host rule with Bob the host, a decided vote.
    all.push_back({"cutscene_voted",[]{auto in=base();Cutscene c;c.key=123456789;c.rule="majority";c.total=3;c.required=2;c.voters={Ann,Bob};c.mineIn=true;c.mineVoted=true;c.deadline=Now+38000;in.cutscenes={c};return withIds(in);},
        [](const State& s,const json::Value& d){auto& x=d.get("decisions").items().at(0);CHECK(x.get("votes").integer()==2&&x.get("mine").string()=="voted"&&x.get("deadline_s").integer()==38);CHECK(option(s,"skip_cutscene_vote")&&!option(s,"skip_cutscene_vote")->enabled);}});
    all.push_back({"cutscene_host",[]{auto in=base();in.players={{Ann,"Ann",false},{Bob,"Bob",true},{Cy,"Cy",false}};in.rules.cutscene="host";
            Cutscene c;c.key=123456789;c.rule="host";c.total=3;c.required=1;c.hostIn=true;c.mineIn=true;in.cutscenes={c};return withIds(in);},
        [](const State& s,const json::Value& d){auto& x=d.get("decisions").items().at(0);CHECK(x.get("host_in").boolean()&&x.get("rule").string()=="host"&&x.get("deadline_s").isNull());CHECK(has(s,"cutscene"));
            bool host=false;for(auto& p:d.get("players").items())if(p.get("name").string()=="Bob"&&p.get("host").boolean())host=true;CHECK(host);}});
    all.push_back({"cutscene_decided",[]{auto in=base();Cutscene c;c.key=123456789;c.rule="majority";c.total=3;c.required=2;c.voters={Ann,Bob};c.mineIn=true;c.mineVoted=true;c.decided=true;in.cutscenes={c};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(d.get("decisions").items().at(0).get("decided").boolean()&&!has(s,"cutscene")&&!option(s,"skip_cutscene_vote"));}});
    all.push_back({"host_save_pending",[]{auto in=base();in.rules.finish="host";in.hostSaving=true;return withIds(in);},
        [](const State& s,const json::Value&){CHECK(has(s,"host_save_pending")&&s.decisions.size()==1&&s.decisions[0].type=="host_save");}});
    all.push_back({"server_offline",[]{auto in=base();in.rules.early="ask";in.rules.readAt=Now-90000;in.health.serverOk=false;in.orders={order(3)};in.heard={heard(Bob,1)};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(has(s,"server_unreachable"));CHECK(s.stale==std::vector<std::string>({"rules"}));
            CHECK(option(s,"finish_early_ask")&&option(s,"finish_early_ask")->why=="server_unreachable");CHECK(d.get("rules").get("age_ms").integer()==90000);}});
    // Bob not heard for 50 s: still counted, shown stale; Cy's announcement expired 130 s ago: gone. The server refuses the announcements.
    all.push_back({"stale_and_older_server",[]{auto in=base();in.orders={order(3)};in.heard={heard(Bob,1,50000),heard(Cy,1,130000)};in.health.announcementsRefused=true;return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(s.orders.at(0).participants.size()==2);   // MUTANT_STORYSTATE_READY_STALE: Cy too
            auto* b=blocker(s,"stale_announcement");CHECK(b&&b->players==std::vector<int64_t>({P(Bob)}));CHECK(has(s,"older_server"));
            CHECK(first(d.get("orders").items().at(0).get("participants"),"name","Bob").get("stale").boolean());}});
    all.push_back({"not_shared",[]{auto in=base();Local one=order(1,0);one.mission=2000;Local many=order(3,0);many.mission=3000;many.destMultiple=true;many.shared=false;
            in.orders={one,many};return withIds(in);},
        [](const State& s,const json::Value&){auto* n=blocker(s,"not_shared");CHECK(n&&n->mission==2000&&n->reason=="single_case");CHECK(has(s,"multiple_destinations",3000));
            CHECK(option(s,"finish_now"));}});
    // The server's view for Ann (her dashboard): every announcement is a participant, names from the server.
    all.push_back({"server_view",[]{auto in=base();in.source="server";in.local=false;in.rules.finish="players";in.rules.early="players";in.rules.cases="players";
            in.heard={heard(Ann,1),heard(Bob,2)};in.units={unit(0,"porter",ann),unit(1,"ground")};
            Ask a;a.mission=M;a.party=Bob;a.nonce=3;a.units={1};a.at=Now;a.name="Bob";in.asks={a};return withIds(in);},
        [](const State& s,const json::Value& d){CHECK(s.orders.at(0).participants.size()==2&&!s.orders.at(0).here);
            CHECK(d.get("source").string()=="server"&&d.get("orders").items().at(0).get("units").get("total").isNull());
            CHECK(s.decisions.at(0).mine=="can_answer"&&option(s,"answer_yes"));}});
    return all;
}

static void goldens(){
    const bool write=std::getenv("STORYSTATE_WRITE")!=nullptr;
    std::ifstream probe(folder()+"/solo_no_order.json");
    if(!write&&!probe){std::fprintf(stderr,"storystate: the goldens are missing (%s)\n",folder().c_str());std::exit(2);}   // not an oracle: a mutant must not pass as killed
    for(auto& sc:scenarios()){
        const auto in=sc.make();const auto s=build(in);const auto d=document(s,Now,At,7);
        sc.check(s,d);
        const std::string dump=d.dump();
        CHECK(dump.size()<SoftBytes);
        for(const char* bad:{"token","player_","relay","\"ip\"","address","\"key\":\""})CHECK(dump.find(bad)==std::string::npos);   // no credentials, account ids or addresses
        const std::string path=folder()+"/"+sc.name+".json";
        if(write){std::string out;pretty(d,out,0);std::ofstream(path)<<out<<"\n";continue;}
        std::ifstream f(path);std::stringstream text;text<<f.rdbuf();
        std::string want;try{want=json::parse(text.str()).dump();}catch(const std::exception&){want="(unreadable "+path+")";}
        if(want!=dump){size_t i=0;while(i<want.size()&&i<dump.size()&&want[i]==dump[i])++i;
            std::fprintf(stderr,"storystate oracle: %s differs from its golden at %zu: ...%s\n",sc.name,i,dump.substr(i>40?i-40:0,120).c_str());++failures;}
        // A document survives its own replay frame.
        auto fs=frames("{\"t\":0,\"state\":"+dump+"}\n");CHECK(fs.size()==1&&fs[0].state.dump()==dump);
    }
}
static void revisions(){
    // What a revision counts: a change of state, not the clock.
    auto in=withIds(base());in.orders={order(3)};in.heard={heard(Bob,1)};
    const auto a=key(build(in));in.now+=5000;in.heard[0].at+=5000;
    CHECK(key(build(in))==a);
    in.heard[0].value=2;CHECK(key(build(in))!=a);
}
static void replay(){
    const std::string one="{\"format\":1,\"source\":\"replay\"}",two="{\"format\":1,\"source\":\"replay\",\"orders\":[]}";
    auto fs=frames("# a recorded session\n{\"t\":0,\"state\":"+one+"}\n\n{\"t\":1500,\"state\":"+two+"}\r\n");
    CHECK(fs.size()==2&&fs[1].t==1500);
    CHECK(frameAt(fs,0).t==0&&frameAt(fs,1499).t==0&&frameAt(fs,1500).t==1500&&frameAt(fs,99999).t==1500);
    auto refused=[](const std::string& text){try{frames(text);return false;}catch(const std::runtime_error&){return true;}};
    CHECK(refused(""));CHECK(refused("{\"t\":0,\"state\":{\"format\":2}}"));   // MUTANT_STORYSTATE_REPLAY_FORMAT
    CHECK(refused("{\"t\":5,\"state\":"+one+"}\n{\"t\":4,\"state\":"+one+"}"));CHECK(refused("{\"state\":"+one+"}"));CHECK(refused("not json"));
}

// The server's endpoint through the same HTTP surface as a browser: who may read it (the rule dashboard), what it shows.
struct Server {
    world::World w{[]{return "token"+std::to_string(++counter);}};world::Front f{w,"secret"};int64_t now=1800000000;
    id::Keys owner=id::makeKeys(),ann=id::makeKeys(),bob=id::makeKeys(),cy=id::makeKeys();
    std::map<std::string,std::string> notice,player;
    Server(){
        w.setOwner(id::account(owner.pub));set("identity=keys");set("cutscene_skip=majority");set("story_early_finish=ask");
        for(auto [keys,name]:{std::pair{&ann,"Ann"},{&bob,"Bob"},{&cy,"Cy"}}){
            auto ticket=w.apiTicket(id::account(keys->pub),now,name).get("ticket").string();
            auto r=w.signInTicket(ticket,"","g",now);CHECK(r.status==200);
            player[name]=w.playerOf(json::parse(r.body).get("session").get("token").string());
            notice[name]=w.apiNoticeToken(id::account(keys->pub),now).get("token").string();CHECK(!player[name].empty()&&!notice[name].empty());}
    }
    void set(const char* text){auto p=w.policy();world::setPolicy(p,text);w.setPolicy(p);}
    int say(const char* name,const std::string& body){return w.eventSay(notice[name],body,now).status;}
    world::Reply read(const std::string& token,const std::string& since=""){
        return f.handle({"GET","/secret/coop/story-state"+(since.empty()?std::string():"?since="+since),"",{{"x-coop-token",token}}},now);}
    world::Reply signedRead(const id::Keys& keys){
        const std::string path="/secret/coop/story-state";world::Request r{"GET",path,"",{}};
        for(auto h:id::signRequest(keys,"GET",path,w.serverId(),"",now,id::newNonce())){for(auto& c:h.first)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[h.first]=h.second;}
        return f.handle(r,now);}
    int64_t party(const char* name){return partyOf(player[name]);}
};
static void server(){
    Server s;
    for(auto& [name,id]:s.player)CHECK(partyOf(id)==world::supplyParty(id));   // the mod names players as the server's events do
    // Owner only (the default rule): a player's notice token is refused, the owner's signed call is not.
    CHECK(s.read(s.notice["Bob"]).status==403);   // MUTANT_STORYSTATE_VISIBILITY
    CHECK(s.read("").status==403&&s.read("wrong").status==403);
    CHECK(s.signedRead(s.owner).status==200&&s.signedRead(s.ann).status==403);
    CHECK(world::presetPolicy("public").dashboard!="players");   // a public server shows it to nobody but its owner unless its host says so
    // Ann and Bob on order 1000 (Bob at the destination); Bob asks to finish early, Ann agrees; Ann and Cy in one cutscene, Cy voted.
    const std::string m="1000";
    CHECK(s.say("Ann","{\"kind\":\"caseready\",\"key\":"+m+",\"value\":1,\"serial\":1,\"number\":414,\"category\":\"main\",\"name\":\"Smart Drug Delivery\"}")==200);
    CHECK(s.say("Bob","{\"kind\":\"caseready\",\"key\":"+m+",\"value\":2,\"serial\":1}")==200);
    CHECK(s.say("Bob","{\"kind\":\"finishask\",\"key\":"+m+",\"value\":5,\"data\":[1,2],\"serial\":2}")==200);
    CHECK(s.say("Ann","{\"kind\":\"finishvote\",\"key\":"+m+",\"value\":5,\"data\":["+std::to_string(s.party("Bob"))+"],\"serial\":2}")==200);
    CHECK(s.say("Ann","{\"kind\":\"cutscene\",\"key\":77,\"value\":1,\"data\":[1,12,1,5]}")==200);
    CHECK(s.say("Cy","{\"kind\":\"cutscene\",\"key\":77,\"value\":2,\"data\":[1,12,2,6]}")==200);
    CHECK(s.w.casesSay(s.notice["Ann"],"{\"op\":\"make\",\"id\":\"u1000.0\",\"mission\":1000,\"unit\":0,\"where\":\"porter\",\"hash\":123,\"item\":456,\"life\":[1,1],\"x\":0,\"y\":0,\"z\":0,\"area\":1,\"flags\":3,\"type\":1}",s.now).status==200);
    s.set("dashboard=players");
    auto r=s.read(s.notice["Bob"]);CHECK(r.status==200);
    auto d=json::parse(r.body);
    CHECK(d.get("source").string()=="server"&&d.get("me").integer()==s.party("Bob")&&d.get("changed").boolean());
    auto& o=d.get("orders").items().at(0);
    CHECK(o.get("mission").integer()==1000&&o.get("participants").items().size()==2);
    CHECK(o.get("number").integer()==414&&o.get("category").string()=="main"&&o.get("name").string()=="Smart Drug Delivery");   // MUTANT_STORYSTATE_REPORTED
    CHECK(first(o.get("participants"),"name","Bob").get("status").string()=="ready"&&first(o.get("participants"),"name","Bob").get("you").boolean());
    CHECK(first(o.get("participants"),"name","Ann").get("status").string()=="under_way");
    CHECK(o.get("cases").items().at(0).get("holder_name").string()=="Ann");
    auto& ask=first(d.get("decisions"),"type","early_finish");
    CHECK(ask.get("mine").string()=="asker"&&ask.get("agreed").integer()==1&&ask.get("of").integer()==1&&ask.get("deadline_s").integer()==60);
    auto& cut=first(d.get("decisions"),"type","cutscene_skip");
    CHECK(cut.get("total").integer()==2&&cut.get("votes").integer()==1&&cut.get("required").integer()==2&&cut.get("mine").string()=="not_in");
    for(auto& [name,id]:s.player)CHECK(r.body.find(id)==std::string::npos&&r.body.find(s.notice[name])==std::string::npos);   // no ids, no tokens
    // Revisions: the same state is the same version (nothing sent again); a change is a new one.
    const auto version=d.get("version").string();
    auto same=json::parse(s.read(s.notice["Ann"],version).body);CHECK(!same.get("changed").boolean()&&same.get("version").string()==version&&!same.has("orders"));   // MUTANT_STORYSTATE_REVISION
    s.now+=3;CHECK(!json::parse(s.read(s.notice["Ann"],version).body).get("changed").boolean());   // the clock alone
    CHECK(s.say("Cy","{\"kind\":\"caseready\",\"key\":"+m+",\"value\":1,\"serial\":1}")==200);
    auto next=json::parse(s.read(s.notice["Ann"],version).body);CHECK(next.get("changed").boolean()&&next.get("revision").integer()>d.get("revision").integer());
    CHECK(first(next.get("decisions"),"type","early_finish").get("mine").string()=="answered");
    // A banned player, the rule off, the rule cargo off.
    s.w.ban(s.player["Cy"],true);CHECK(s.read(s.notice["Cy"]).status==403);s.w.ban(s.player["Cy"],false);
    s.set("cargo=off");auto off=json::parse(s.signedRead(s.owner).body);CHECK(off.get("orders").items().empty());   // MUTANT_STORYSTATE_CARGO_RULE
    s.set("cargo=on");s.set("dashboard=off");CHECK(s.signedRead(s.owner).status==403&&s.read(s.notice["Ann"]).status==403);
}
int main(){
    CHECK(partyOf("")==0&&partyOf(ann)>0&&partyOf(ann)!=partyOf(bob)&&partyOf(ann)<=(int64_t(1)<<52));
    goldens();revisions();replay();server();
    if(failures){std::fprintf(stderr,"storystate: %u failed\n",failures);return 1;}
    std::puts("storystate: golden documents, blockers, options, deadlines, revisions and replay frames hold");
    return 0;
}
