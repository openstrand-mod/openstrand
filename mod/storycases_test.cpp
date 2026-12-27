// Story order tracker oracles: which orders are shared, the readiness announcements and the "hand in together" meeting, the server's
// story rules. The cargo of these orders is the case ledger's (caseledger_test.cpp).
#include "storycases.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include "../common/test_support.h"
using namespace mod;
using namespace mod::storycases;
constexpr uint64_t M=10;
static View view(unsigned count=3){View v;v.orders={{M,orders::Progress,2,0}};v.porter=Place{1,2,3};
    for(unsigned i=0;i<count;++i){orders::Unit u;u.mission=M;u.unit=uint8_t(i);u.state=orders::NotDelivered;v.units.push_back(u);}return v;}
static void hear(Share& s,std::vector<groupevents::Event> events,uint64_t now=1000,const std::string& version="server-1"){
    groupevents::Answer a;a.read=true;a.version=version;a.events=std::move(events);s.hear(a,now);
}
static size_t says(const Step& s,const char* kind,int value){size_t n=0;for(auto& e:s.say)if(e.kind==kind&&e.value==value)++n;return n;}
// Which orders are shared: a story order under way with at least two cases and one goal point; nothing else, and nothing while loading.
static void scope(){
    {Share s;auto v=view();s.step(v,1000);CHECK(s.underWay()==std::set<uint64_t>{M});}
    {Share s;auto v=view(2);v.units[1].extra=true;s.step(v,1000);CHECK(s.underWay().empty());}   // one case and a row that is none
    for(auto detail:{uint8_t(0),uint8_t(1)}){Share s;auto v=view();v.orders[0].detail=detail;s.step(v,1000);CHECK(s.underWay().count(M));}
    for(auto detail:{uint8_t(2),uint8_t(3)}){Share s;auto v=view();v.orders[0].detail=detail;s.step(v,1000);CHECK(s.underWay().empty());}   // standard orders are the group orders'
    for(auto state:{orders::Available,uint16_t(8),uint16_t(16)}){Share s;auto v=view();v.orders[0].state=state;s.step(v,1000);CHECK(s.underWay().empty());}
    {Share s;auto v=view();v.orders[0].result=orders::Completed;s.step(v,1000);CHECK(s.underWay().empty());}   // its last hand-in ended it
    {Share s;auto v=view(1);s.step(v,1000);CHECK(s.underWay().empty());}                                    // one case cannot be split
    {Share s;auto v=view();v.multipleGoals.insert(M);s.step(v,1000);CHECK(s.underWay().empty());}
    {Share s;auto v=view();v.loading=true;s.step(v,1000);CHECK(s.underWay().empty());v.loading=false;s.step(v,2000);CHECK(s.underWay().count(M));
     v.loading=true;s.step(v,3000);CHECK(s.underWay().empty());}
    {Share s;auto v=view();s.step(v,1000);s.reset();CHECK(s.underWay().empty()&&s.timed().empty());}
    // An order's countdown is shared whatever its cargo: no case, one case, several goals; but only a story order in progress, while the story's orders are shared.
    for(unsigned cases:{0u,1u,3u}){Share s;auto v=view(cases);s.step(v,1000);CHECK(s.timed()==std::set<uint64_t>{M});}
    {Share s;auto v=view(0);v.multipleGoals.insert(M);s.step(v,1000);CHECK(s.timed().count(M)&&s.underWay().empty());}
    {Share s;auto v=view(0);s.step(v,1000);v.sharing=false;s.step(v,2000);CHECK(s.timed().empty());}
    {Share s;auto v=view(0);v.orders[0].detail=2;s.step(v,1000);CHECK(s.timed().empty());}
    {Share s;auto v=view(0);s.step(v,1000);v.loading=true;s.step(v,2000);CHECK(s.timed().empty());}
    {Share s;auto v=view(0);v.orders[0].state=orders::Available;s.step(v,1000);CHECK(s.timed().empty());}
}
static void restarts(){
    // After a PC restart the time since boot starts again: the sequences still grow, or the server would refuse every message.
    uint64_t last=0;auto serials=[&](Share& s,View& v,uint64_t now){uint64_t low=~uint64_t(0);for(auto& e:s.step(v,now).say){low=std::min<uint64_t>(low,uint64_t(e.serial));last=std::max<uint64_t>(last,uint64_t(e.serial));}return low;};
    auto v=view();v.wall=1796000000000ull;Share before;serials(before,v,900000000);const auto high=last;CHECK(high>0);
    v.wall+=60000;Share after;CHECK(serials(after,v,5000)>high);
}
static std::string policy(const std::string& cases="players",const std::string& finish="players"){
    return "{\"format\":1,\"settings\":[{\"key\":\"story_cases\",\"value\":\""+cases+"\"},{\"key\":\"story_finish\",\"value\":\""+finish+"\"}]}";
}
static void serverRules(){
    for(auto cases:{"players","off","on"})for(bool own:{false,true})for(bool orders:{false,true}){
        Policy p;p.read(policy(cases),1000);auto s=p.settings(own,orders,1000);
        CHECK(s.sharing==(orders&&(std::string(cases)=="players"?own:std::string(cases)=="on")));
        CHECK(s.needsOrders==(std::string(cases)=="on"&&!orders));
    }
    const std::vector<std::string> unreadable{"","{}","{\"format\":2,\"settings\":[]}",policy()+"bad",
        "{\"format\":1,\"settings\":[{\"key\":\"story_cases\",\"value\":\"on\"},{\"key\":\"story_cases\",\"value\":\"off\"}]}"};
    for(bool own:{false,true})for(bool orders:{false,true}){
        // Readable but without a rule, or with a value this mod does not know: the player's own settings.
        for(auto body:{std::string("{\"format\":1,\"settings\":[]}"),policy("bad")}){
            Policy p;p.read(policy("on"),1000);p.read(body,2000);
            auto s=p.settings(own,orders,2000);CHECK(s.sharing==(own&&orders)&&!s.needsOrders);}
        // Unreadable: the last good answer stays until it is stale, then the own settings; before any good answer the own settings.
        for(auto& body:unreadable){
            Policy p;p.read(policy("on"),1000);p.read(body,2000);
            auto s=p.settings(own,orders,2000);CHECK(s.sharing==orders);
            s=p.settings(own,orders,1001+PolicyAgeMs);CHECK(s.sharing==(own&&orders));
            Policy first;first.read(body,1000);s=first.settings(own,orders,1000);CHECK(s.sharing==(own&&orders));}
    }
    // The retired rules in an older server's answer are not read.
    {Policy p;p.read("{\"format\":1,\"settings\":[{\"key\":\"story_take_cases\",\"value\":\"share\"},{\"key\":\"story_last_case\",\"value\":\"always\"},{\"key\":\"story_delivered_cargo\",\"value\":\"keep\"},{\"key\":\"story_cases\",\"value\":\"on\"}]}",1000);
     CHECK(p.settings(false,true,1000).sharing);}
    Policy logged;logged.read(policy("on"),1000);
    CHECK(!logged.noticeOrders(logged.settings(false,true,1000)));
    CHECK(logged.noticeOrders(logged.settings(false,false,1000)));
    CHECK(!logged.noticeOrders(logged.settings(false,false,2000)));
    logged.read(policy("players"),3000);logged.read(policy("on"),4000);
    CHECK(!logged.noticeOrders(logged.settings(false,false,4000)));
    Policy p;CHECK(!p.settings(false,true,0).sharing);p.read(policy("on"),1000);
    CHECK(p.settings(false,true,1000+PolicyAgeMs).sharing);
    for(auto t:{uint64_t(999),1001+PolicyAgeMs})CHECK(!p.settings(false,true,t).sharing);
    p.read(policy("players"),4000);CHECK(!p.settings(false,true,4000).sharing&&p.settings(true,true,4000).sharing);
    {Policy h;h.read("{\"format\":1,\"story_finish_host\":true,\"settings\":[{\"key\":\"story_save\",\"value\":\"on\"}]}",1000);auto s=h.settings(true,true,1000);CHECK(s.hostFinish&&s.storySave);
     h.read("{\"format\":1,\"settings\":[{\"key\":\"story_save\",\"value\":\"off\"}]}",2000);s=h.settings(true,true,2000);CHECK(!s.hostFinish&&!s.storySave);}
    for(auto rule:{"players","each","together","host"})for(auto own:{"each","together","host"}){
        Policy q;q.read(policy("players",rule),1000);
        CHECK(q.settings(true,true,1000,own).finish==(std::string(rule)=="players"?own:rule));
        CHECK(q.settings(true,true,1001+PolicyAgeMs,own).finish==own);
    }
}
static void leadRule(){
    // story_lead: the server's rule beats the player's own; players, a stale or a missing answer leave the player's own; a value this mod does not know is players.
    auto body=[](const std::string& lead){return "{\"format\":1,\"settings\":[{\"key\":\"story_lead\",\"value\":\""+lead+"\"}]}";};
    for(auto rule:{"players","each","one"})for(auto own:{"each","one"}){
        Policy q;q.read(body(rule),1000);
        CHECK(q.settings(true,true,1000,"each","allow",own).lead==(std::string(rule)=="players"?own:rule));
        CHECK(q.settings(true,true,1001+PolicyAgeMs,"each","allow",own).lead==own);}
    Policy none;CHECK(none.settings(true,true,1000).lead=="each"&&none.settings(true,true,1000,"each","allow","one").lead=="one");
    Policy odd;odd.read(body("many"),1000);CHECK(odd.settings(true,true,1000,"each","allow","one").lead=="one");
    Policy twice;twice.read("{\"format\":1,\"settings\":[{\"key\":\"story_lead\",\"value\":\"one\"},{\"key\":\"story_lead\",\"value\":\"each\"}]}",1000);
    CHECK(twice.settings(true,true,1000,"each","allow","one").lead=="one");   // a doubled rule is not a policy: the player's own stands
    Policy keep;keep.read(body("one"),1000);keep.read("not json",2000);CHECK(keep.settings(true,true,2000,"each","allow","each").lead=="one");
}
static groupevents::Event ready(int value=1,uint64_t stamp=1,int64_t player=99){auto e=groupevents::Event{"caseready",int64_t(M),value,player};e.stamp=stamp;return e;}
static void finishTogether(){
    // The announcements are renewable. Terminal screens (no goal read) retain the goal.
    {Share s;auto v=view();v.goals[M]=*v.porter;auto st=s.step(v,1000);CHECK(says(st,"caseready",2)==1);
     CHECK(says(s.step(v,2000),"caseready",2)==0);v.goals.clear();CHECK(says(s.step(v,11000),"caseready",2)==1);
     v.porter=Place{1000,2000,3000};CHECK(says(s.step(v,12000),"caseready",1)==1);
     v.sharing=false;CHECK(says(s.step(v,13000),"caseready",0)==1);CHECK(says(s.step(v,14000),"caseready",0)==0);}
    {Share s;auto v=view();v.goals[M]=*v.porter;s.step(v,1000);v.connected=false;CHECK(says(s.step(v,2000),"caseready",0)==1);}   // offline: withdrawn
    {Share s;auto v=view();v.finish="together";v.goals[M]=*v.porter;s.step(v,1000);
     hear(s,{ready()},2000);auto st=s.step(v,2000);CHECK(st.info==std::vector<std::string>{"1 of 2 players are at the destination. Waiting for the others."});
     CHECK(s.step(v,3000).info.empty());auto own=ready(2,2,100);own.own=true;hear(s,{own},3100);CHECK(s.step(v,3200).info.empty());   // his own echo does not count
     hear(s,{ready(2,2)},4000);st=s.step(v,4000);CHECK(st.info==std::vector<std::string>{"Everyone is here: hand in now."});CHECK(s.step(v,4100).info.empty());
     // Walking away and another player leaving cannot undo the latch (no new waiting line); a loading screen keeps the meeting.
     hear(s,{ready(1,3)},5000);CHECK(s.step(v,5000).info.empty());
     v.loading=true;s.step(v,6000);v.loading=false;hear(s,{ready(1,4)},7000);CHECK(s.step(v,7000).info.empty());
     // An order that is under way but not shared for a moment (one case read) keeps it too.
     auto units=v.units;v.units.resize(1);s.step(v,7500);v.units=units;hear(s,{ready(2,5)},7600);CHECK(s.step(v,7600).info.empty());
     // The order ending ends the meeting: the next order of the same number starts again.
     v.orders[0].state=16;s.step(v,8000);v.orders[0].state=orders::Progress;hear(s,{ready(2,7)},9000);st=s.step(v,9000);CHECK(st.info==std::vector<std::string>{"Everyone is here: hand in now."});}
    // A stale or withdrawn participant stops counting; old/duplicate pages cannot resurrect an earlier readiness.
    {Share s;auto v=view();v.finish="together";v.goals[M]=*v.porter;s.step(v,1000);
     hear(s,{ready(2,2),ready(1,3)},2000);CHECK(s.step(v,2000).info.size()==1);hear(s,{ready(2,2)},3000);CHECK(s.step(v,3000).info.empty());   // the old page does not make him ready again
     CHECK(s.step(v,122000).info.empty());   // his announcement lapsed: alone, nobody to wait for
     hear(s,{ready(1,4)},123000);CHECK(s.step(v,123000).info.size()==1);   // he is back, not at the destination yet: the count is told again
     hear(s,{ready(2,5)},124000);CHECK(s.step(v,124000).info==std::vector<std::string>{"Everyone is here: hand in now."});}
    {Share s;auto v=view();v.finish="together";v.goals[M]=*v.porter;s.step(v,1000);hear(s,{ready()},2000);
     CHECK(s.step(v,2000).info.size()==1);CHECK(s.step(v,3000).info.empty());hear(s,{ready(0,2)},4000);CHECK(s.step(v,4000).info.empty());
     hear(s,{ready(1,3)},5000);CHECK(s.step(v,5000).info.size()==1);CHECK(s.step(v,6000).info.empty());}
    // Only the player who chose together waits: each and host say nothing.
    for(auto finish:{"each","host"}){Share s;auto v=view();v.finish=finish;v.goals[M]=*v.porter;s.step(v,1000);hear(s,{ready(2)},2000);CHECK(s.step(v,2000).info.empty());}
    // An old server's permanent refusal means each for the session, with one explanation and no more announcements.
    {Share s;auto v=view();v.finish="together";v.goals[M]=*v.porter;s.step(v,1000);
     hear(s,{ready(2)},2000);groupevents::Answer a;a.readyRefused=true;s.hear(a,3000);
     auto st=s.step(v,3000);CHECK(st.log.size()==1&&says(st,"caseready",2)==0&&st.info.empty());CHECK(s.step(v,14000).log.empty());
     CHECK(s.announcementsRefused());s.reset();auto after=s.step(v,15000);CHECK(std::none_of(after.log.begin(),after.log.end(),[](auto& text){return text.find("using each")!=std::string::npos;}));}
}
// What finishing early reads here (earlyfinish.h): the rule, and who else takes part in an order.
static void earlyRule(){
    for(auto rule:{"players","allow","ask","all"})for(auto own:{"allow","ask","all"}){
        Policy p;p.read("{\"format\":1,\"settings\":[{\"key\":\"story_early_finish\",\"value\":\""+std::string(rule)+"\"}]}",1000);
        auto s=p.settings(true,true,1000,"each",own);
        CHECK(s.earlyFinish==(std::string(rule)=="players"?own:rule)&&s.earlyByServer==(std::string(rule)!="players"));
        s=p.settings(true,true,1001+PolicyAgeMs,"each",own);CHECK(s.earlyFinish==own&&!s.earlyByServer);
        p.read("{\"format\":1,\"settings\":[{\"key\":\"story_early_finish\",\"value\":\"never\"}]}",2000);CHECK(p.settings(true,true,2000,"each",own).earlyFinish==own);
    }
    Share s;auto v=view();s.step(v,1000);auto mine=ready(1,1,5);mine.own=true;auto other=ready(2,2,6),old=ready(1,3,7),gone=ready(0,4,8);old.age=119;
    hear(s,{mine,other,old,gone},1000);
    CHECK(s.others(M,1000)==std::set<int64_t>({6,7})&&s.others(M,2001)==std::set<int64_t>{6}&&s.others(M,121001).empty()&&s.others(11,1000).empty());
    CHECK(s.underWay().count(M)&&!s.announcementsRefused());
}
// The order text the announcing mod reports (ordernames.h): the number, category and name ride on every caseready, so a
// server's story document has them without reading a game.
static void orderText(){
    {Share s;auto v=view();v.goals[M]=*v.porter;OrderText t;t.number=414;t.category=0;t.name="Smart Drug Delivery";v.texts[M]=t;
     size_t n=0;for(auto& e:s.step(v,1000).say)if(e.kind=="caseready"){++n;CHECK(e.number==414&&e.category=="main"&&e.name=="Smart Drug Delivery");}
     CHECK(n==1);}
    {Share s;auto v=view();v.goals[M]=*v.porter;   // no order text: empty fields, as an older reader leaves them
     for(auto& e:s.step(v,1000).say)if(e.kind=="caseready")CHECK(e.number==0&&e.category.empty()&&e.name.empty());}
}
int main(){earlyRule();finishTogether();orderText();restarts();serverRules();leadRule();scope();if(failures)return 1;std::puts("storycases oracles passed");}
