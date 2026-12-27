// Finishing a shared story order with cases missing (earlyfinish.h), without a game: the gate's answer, the question, the
// votes and the permission, with a fake server that keeps one entry per player (world/storycases_test.cpp has the real one).
#include "earlyfinish.h"
#include <algorithm>
#include <cstdio>
#include <memory>
#include "../common/test_support.h"
using namespace mod;
using namespace mod::earlyfinish;
using handin::Choice;
using handin::Verdict;
// A question on screen: another player's, or this player's own.
static bool asking(const std::string& hud){return hud.find(" wants to finish ")!=std::string::npos||hud.find("Asking your group")==0;}
constexpr uint64_t M=10,M2=11;
static handin::Group group(std::vector<uint8_t> in,Choice choice=Choice::Complete,uint64_t m=M){
    handin::Group g;g.order=m;g.record=1;g.choice=choice;for(auto u:in)g.units.push_back({1,u,1});return g;}
static handin::Batch batch(std::vector<uint8_t> in,Choice choice=Choice::Complete){handin::Batch b;b.known=true;b.terminal=1;b.groups={group(std::move(in),choice)};return b;}
static std::vector<orders::Unit> rows(unsigned n,uint64_t m=M){std::vector<orders::Unit> out;for(unsigned i=0;i<n;++i){orders::Unit u;u.mission=m;u.unit=uint8_t(i);u.state=orders::NotDelivered;out.push_back(u);}return out;}
static View view(Rule rule,std::set<int64_t> others,uint64_t at=1000,unsigned n=6){
    View v;v.rule=rule;v.sharing=v.connected=true;v.at=at;v.orders[M]=std::move(others);v.units=rows(n);return v;}
static bool told(const std::vector<std::string>& lines,const std::string& text){return std::find(lines.begin(),lines.end(),text)!=lines.end();}
// Players over a server that keeps the newest entry per (kind, order, player); party of player i is i+1.
struct Net {
    struct Player {std::unique_ptr<Finish> f;View v;bool on=true,key=false,blocked=false;std::vector<std::string> info,log;std::string hud;uint64_t serial=0;std::vector<storydialog::Want> dialogs;};
    std::vector<Player> p;std::map<std::tuple<std::string,int64_t,int64_t>,groupevents::Event> kept;uint64_t now=1000,stamp=0;std::string epoch="server";
    bool old=false;unsigned posts=0;
    explicit Net(unsigned n,Rule rule=Rule::Ask):p(n){for(unsigned i=0;i<n;++i){p[i].f=std::make_unique<Finish>(5000+i);p[i].v=view(rule,{});}members();}
    void members(){for(unsigned i=0;i<p.size();++i){auto& o=p[i].v.orders;if(!o.count(M))continue;o[M].clear();
        for(unsigned j=0;j<p.size();++j)if(i!=j&&p[j].on&&p[j].v.orders.count(M))o[M].insert(j+1);}}
    groupevents::Answer answer(unsigned i){groupevents::Answer a;a.read=true;a.version=epoch+"-"+std::to_string(stamp);
        groupevents::Event ready{"caseready",int64_t(M),1,int64_t(i+1)};ready.own=true;ready.stamp=1;a.events.push_back(ready);
        for(auto& [k,e]:kept){auto x=e;x.own=e.party==int64_t(i+1);a.events.push_back(x);}return a;}
    void look(){for(auto& x:p){x.v.at=now;x.f->look(x.v);}}
    void tick(unsigned ms=1000){
        members();look();
        for(unsigned i=0;i<p.size();++i){auto& x=p[i];if(!x.on)continue;
            x.f->hear(answer(i),now);x.f->hold(x.key,x.blocked,now);auto st=x.f->step(now);
            x.info.insert(x.info.end(),st.info.begin(),st.info.end());x.log.insert(x.log.end(),st.log.begin(),st.log.end());x.hud=st.hud;x.dialogs=st.dialogs;
            for(auto e:st.say){++posts;CHECK(e.serial>x.serial);x.serial=e.serial;
                if(old){groupevents::Answer a;a.finishRefused=true;x.f->hear(a,now);continue;}
                CHECK(world::storycases::finishValid(e.kind,e.key,e.value,e.place,e.data));
                e.party=i+1;e.stamp=++stamp;e.name="Porter"+std::to_string(i);kept[{e.kind,e.key,e.party}]=e;}}
        now+=ms;
    }
    void run(unsigned n){while(n--)tick();}
    Verdict hand(unsigned i,handin::Batch b){members();look();return p[i].f->decide(b,now);}
    void vote(unsigned i){p[i].key=true;run(3);p[i].key=false;}   // down, held 1 s, up
    int64_t nonce(unsigned i){auto it=kept.find({"finishask",int64_t(M),int64_t(i+1)});return it==kept.end()?0:it->second.value;}
    bool said(unsigned i,const std::string& t){return told(p[i].info,t);}
    // The dialog of player i whose id starts with `kind` ("early:ask" or "early:wait"), or null.
    const storydialog::Want* dialog(unsigned i,const std::string& kind){for(auto& w:p[i].dialogs)if(w.id.rfind(kind,0)==0)return &w;return nullptr;}
    void choose(unsigned i,const std::string& kind,int row,storydialog::Outcome o=storydialog::Outcome::Row){
        if(auto* w=dialog(i,kind)){auto id=w->id;p[i].f->answered(id,o,row,now);}}
    void dialogsOn(){for(auto& x:p)x.v.dialogs=true;}
};
static const char* Agreed="Your group agreed: confirm again to finish.";
static const char* Late="Your group did not agree in time.";
static void gate(){
    // What is missing: open rows neither included, nor handed in by a friend, nor stored by this terminal already.
    CHECK(*missing(group({0,1}),rows(3),{})==std::set<uint8_t>{2});
    CHECK(missing(group({0,1}),rows(3),{orders::UnitSync::key(M,2)})->empty());
    CHECK(missing(group({0,1,2}),rows(3),{})->empty());
    {auto g=group({0,1});g.units.push_back({0,2,2});CHECK(missing(g,rows(3),{})->empty());}   // stored by an earlier partial delivery
    {auto r=rows(3);r[2].state=orders::Delivered;CHECK(missing(group({0,1}),r,{})->empty());}
    {auto r=rows(3);r[2].state=9;CHECK(!missing(group({0,1}),r,{}));}
    {auto r=rows(3);r.push_back(r[2]);CHECK(!missing(group({0,1}),r,{}));}
    {   // The order's own list ends before the last row: that one is never missing, taken along or not.
        auto r=rows(3);r[2].extra=true;CHECK(missing(group({0,1}),r,{})->empty());CHECK(missing(group({0,1,2}),r,{})->empty());
        CHECK(*missing(group({0}),r,{})==std::set<uint8_t>{1});}
    CHECK(!missing(group({0}),{},{})&&!missing(group({0,5}),rows(3),{}));
    CHECK(missing(group({0},Choice::Complete,M2),rows(3),{})==std::nullopt);
    auto ask=[&](View v,handin::Batch b,uint64_t now=1000){Finish f;f.look(std::move(v));return f.decide(b,now);};
    for(auto rule:{Rule::Ask,Rule::All}){
        CHECK(ask(view(rule,{2}),batch({0}))==Verdict::Back);                       // minimum one, five left out
        CHECK(ask(view(rule,{2}),batch({0,1,2,3,4,5}))==Verdict::Pass);             // minimum all
        CHECK(ask(view(rule,{}),batch({0}))==Verdict::Pass);                        // alone
        CHECK(ask(view(rule,{2}),batch({0},Choice::Partial))==Verdict::Pass);
        CHECK(ask(view(rule,{2}),batch({0},Choice::Omitted))==Verdict::Pass);
        {auto b=batch({0});b.known=false;CHECK(ask(view(rule,{2}),b)==Verdict::Pass);}
        {auto v=view(rule,{2});for(unsigned u=1;u<6;++u)v.arrived.insert(orders::UnitSync::key(M,u));CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.units.clear();CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.units[3].state=77;CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.orders.clear();CHECK(ask(v,batch({0}))==Verdict::Pass);}   // not a shared order under way
        {auto v=view(rule,{2});v.sharing=false;CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.connected=false;CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.loading=true;CHECK(ask(v,batch({0}))==Verdict::Pass);}
        {auto v=view(rule,{2});v.announced=false;CHECK(ask(v,batch({0}))==Verdict::Pass);}
        CHECK(ask(view(rule,{2}),batch({0}),1000+ViewMs)==Verdict::Back);
        CHECK(ask(view(rule,{2}),batch({0}),1001+ViewMs)==Verdict::Pass);           // an old picture is no picture
        // Two orders at one terminal: one of them early holds the whole hand-in back; a foreign order does not.
        {auto v=view(rule,{2});v.orders[M2]={2};auto more=rows(2,M2);v.units.insert(v.units.end(),more.begin(),more.end());
         auto b=batch({0,1,2,3,4,5});b.groups.push_back(group({0},Choice::Complete,M2));CHECK(ask(v,b)==Verdict::Back);
         b.groups[1]=group({0},Choice::Complete,99);CHECK(ask(v,b)==Verdict::Pass);
         b.groups[1]=group({0},Choice::Partial,M2);CHECK(ask(v,b)==Verdict::Pass);}
    }
    CHECK(ask(view(Rule::Allow,{2}),batch({0}))==Verdict::Pass);
    {Finish f;CHECK(!f.needed(1000)&&f.idle());f.look(view(Rule::Allow,{2}));CHECK(!f.needed(1000));
     f.look(view(Rule::All,{}));CHECK(f.needed(1000)&&!f.needed(1001+ViewMs));f.look(view(Rule::Ask,{2}));CHECK(f.needed(1000));
     auto v=view(Rule::All,{2});v.orders.clear();f.look(v);CHECK(!f.needed(1000));v=view(Rule::All,{2});v.sharing=false;f.look(v);CHECK(!f.needed(1000));
     groupevents::Answer a;a.finishRefused=true;f.hear(a,1000);f.look(view(Rule::Ask,{2}));CHECK(!f.needed(1000));f.look(view(Rule::All,{2}));CHECK(f.needed(1000));}
    CHECK(ruleFrom("allow")==Rule::Allow&&ruleFrom("ask")==Rule::Ask&&ruleFrom("all")==Rule::All&&ruleFrom("x")==Rule::Allow);
    Finish f;f.look(view(Rule::All,{2}));CHECK(f.decide(batch({0,1}),1000)==Verdict::Back);
    auto st=f.step(1000);CHECK(st.info==std::vector<std::string>{"Every case is needed: 4 still missing. You can make a partial delivery."}&&st.say.empty()&&st.hud==st.info[0]);
}
static void agree(unsigned n){
    Net s(n);s.run(2);
    CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);s.run(3);
    CHECK(s.said(0,"Asking your group to finish early: 3 cases missing.")&&s.nonce(0)>0);
    for(unsigned i=1;i<n;++i)CHECK(s.p[i].hud=="Porter0 wants to finish the order with 3 cases missing. Hold F10 to agree.");
    CHECK(s.p[0].hud.find("Asking your group to finish early: 0 of "+std::to_string(n-1)+" agreed, ")==0);
    CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);   // asked again while the question stands: the same question
    auto nonce=s.nonce(0);s.run(1);CHECK(s.nonce(0)==nonce);
    for(unsigned i=1;i<n;++i){CHECK(!s.said(0,Agreed));s.vote(i);s.run(2);CHECK(!asking(s.p[i].hud)&&s.said(i,"You agreed to finish the order early."));
        if(i+1<n)CHECK(s.p[0].hud.find("Asking your group to finish early: "+std::to_string(i)+" of "+std::to_string(n-1)+" agreed, ")==0);}
    CHECK(s.said(0,Agreed)&&s.p[0].hud=="Your group agreed: confirm again to finish.");s.run(2);CHECK(s.nonce(0)==0);   // agreed: the question is over, the permission stays on screen
    // A larger gap than the agreed one is another question; the agreed one or less passes, once.
    CHECK(s.hand(0,batch({0,1}))==Verdict::Back);
    s.run(1);CHECK(s.hand(0,batch({0,1,2}))==Verdict::Pass);
    CHECK(s.hand(0,batch({0,1,2,3}))==Verdict::Pass);   // the page's second confirm of the same hand-in
    s.run(17);CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);
}
static void timing(){
    {Net s(2);s.run(1);CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(59);CHECK(!s.said(0,Late));s.run(3);   // an idle player never agrees
     CHECK(s.said(0,Late)&&!s.said(0,Agreed));s.run(1);CHECK(s.nonce(0)==0&&!asking(s.p[1].hud)&&!asking(s.p[0].hud));
     auto asks=[&]{return std::count(s.p[0].info.begin(),s.p[0].info.end(),"Asking your group to finish early: 5 cases missing.");};
     CHECK(asks()==1&&s.hand(0,batch({0}))==Verdict::Back);s.run(3);CHECK(asks()==2&&s.nonce(0)>0);}
    {Net s(3);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(60);CHECK(s.said(0,Late)&&!s.said(0,Agreed));}   // one of two is not agreement
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(3);CHECK(s.said(0,Agreed));s.run(110);CHECK(s.hand(0,batch({0}))==Verdict::Pass);}
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(3);CHECK(s.said(0,Agreed));s.run(121);CHECK(s.hand(0,batch({0}))==Verdict::Back);}   // the permission ran out
    // At most one question per 10 s: a different one at once is held back without a message to the group.
    {Net s(2);s.run(1);s.hand(0,batch({0,1}));s.run(1);auto first=s.nonce(0);CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(1);
     CHECK(s.nonce(0)==first&&s.said(0,"Wait a few seconds before you ask your group again."));s.run(9);
     CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(1);CHECK(s.nonce(0)>first);}
    // Repeats are few, and a lost first message is made good by one.
    {Net s(2);s.run(1);auto before=s.posts;s.hand(0,batch({0}));s.run(2);s.kept.clear();s.run(12);CHECK(s.nonce(0)>0&&s.p[1].hud.find("Porter0 wants")==0);s.run(30);CHECK(s.posts-before<=14);}
    // A question says its 60 s once: repeats do not make it longer for the others.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(50);CHECK(asking(s.p[1].hud));s.p[0].on=false;auto keep=s.p[1].v.orders;
     s.p[1].v.orders[M]={1};for(unsigned i=0;i<14;++i){s.p[1].v.at=s.now;s.p[1].f->look(s.p[1].v);auto e=s.kept.begin()->second;e.stamp=++s.stamp;e.own=false;
         groupevents::Answer a;a.read=true;a.version="server-9";a.events={e};s.p[1].f->hear(a,s.now);s.p[1].f->hold(false,false,s.now);s.p[1].hud=s.p[1].f->step(s.now).hud;s.now+=1000;}
     CHECK(!asking(s.p[1].hud));}
    // A dead asker's question ends by itself where it was heard.
    {Finish f;f.look(view(Rule::Ask,{2}));groupevents::Event e{"finishask",int64_t(M),9,2,{},{1,2}};e.stamp=1;e.age=30;
     groupevents::Answer a;a.read=true;a.version="s-1";a.events={e};f.hear(a,1000);CHECK(asking(f.step(1000).hud));
     f.look(view(Rule::Ask,{2},30999));CHECK(asking(f.step(30999).hud));f.look(view(Rule::Ask,{2},31000));CHECK(!asking(f.step(31000).hud));}
}
static void voters(){
    // Holding the key, not touching it; a press that began earlier is not an answer to this question.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.p[1].key=true;s.tick(500);s.tick(400);s.p[1].key=false;s.run(5);CHECK(!s.said(0,Agreed));
     s.vote(1);s.run(2);CHECK(s.said(0,Agreed));}
    {Net s(2);s.run(1);s.p[1].key=true;s.run(2);s.hand(0,batch({0}));s.run(8);CHECK(!s.said(1,"You agreed to finish the order early.")&&!s.said(0,Agreed));
     s.p[1].key=false;s.run(1);s.vote(1);s.run(2);CHECK(s.said(0,Agreed));}
    // A cutscene vote has the key and the line.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.p[1].blocked=true;s.run(3);CHECK(!asking(s.p[1].hud));s.p[1].key=true;s.run(5);CHECK(!s.said(0,Agreed));
     s.p[1].blocked=false;s.run(5);CHECK(!s.said(0,Agreed));s.p[1].key=false;s.run(1);s.vote(1);s.run(2);CHECK(s.said(0,Agreed));}
    // A new question needs a new answer.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(50);s.p[1].v.sharing=false;s.run(12);CHECK(s.said(0,Late));s.p[1].v.sharing=true;
     s.run(1);s.hand(0,batch({0}));s.run(3);CHECK(!s.said(0,Agreed)&&s.p[1].hud.find("Porter0 wants")==0);}
    {Net s(3);s.run(1);s.hand(0,batch({0,1}));s.run(2);s.vote(1);s.run(12);CHECK(!s.said(0,Agreed));
     s.hand(0,batch({0}));s.run(3);   // a larger gap: another question
     CHECK(s.p[1].hud=="Porter0 wants to finish the order with 5 cases missing. Hold F10 to agree.");
     s.vote(2);s.run(3);CHECK(!s.said(0,Agreed));s.vote(1);s.run(3);CHECK(s.said(0,Agreed));}
    // A player's old answer is not an answer to a later question of the same player (nonces differ).
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(3);CHECK(s.said(0,Agreed));
     CHECK(s.hand(0,batch({0}))==Verdict::Pass);s.run(20);s.p[0].info.clear();CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(3);CHECK(!s.said(0,Agreed));}
    // Two questions at once: one answer at a time; the second appears when the first is over.
    {Net s(3);s.run(1);s.hand(0,batch({0}));s.run(2);s.hand(1,batch({0,1}));s.run(3);CHECK(s.p[2].hud.find("Porter0 wants")==0&&s.p[1].hud.find("Porter0 wants")==0&&s.p[0].hud.find("Porter1 wants")==0);
     s.vote(2);s.run(2);CHECK(!asking(s.p[2].hud));s.vote(1);s.run(5);CHECK(s.said(0,Agreed)&&!s.said(1,Agreed));
     CHECK(s.p[2].hud.find("Porter1 wants")==0);s.vote(2);s.vote(0);s.run(3);CHECK(s.said(1,Agreed));}
    // A vote meant for another player's question.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);groupevents::Event e{"finishvote",int64_t(M),s.nonce(0),2,{},{3}};e.stamp=++s.stamp;s.kept[{"finishvote",int64_t(M),2}]=e;s.run(3);CHECK(!s.said(0,Agreed));}
    // A stranger's question (not taking part in this order), and one of an order not under way here, is not shown.
    {Finish f;f.look(view(Rule::Ask,{2}));groupevents::Event e{"finishask",int64_t(M),9,3,{},{1}};e.stamp=1;groupevents::Answer a;a.read=true;a.version="s-1";a.events={e};
     e.key=int64_t(M2);e.party=2;a.events.push_back(e);f.hear(a,1000);CHECK(!asking(f.step(1000).hud));}
    // One's own answer and question are never somebody else's, whatever the picture says.
    {Finish f;auto v=view(Rule::Ask,{1});f.look(v);CHECK(f.decide(batch({0}),1000)==Verdict::Back);auto st=f.step(1000);CHECK(st.say.size()==1);
     auto mine=st.say[0];mine.party=1;mine.own=true;mine.stamp=1;groupevents::Event vote{"finishvote",int64_t(M),mine.value,1,{},{1}};vote.own=true;vote.stamp=2;
     groupevents::Answer a;a.read=true;a.version="s-1";a.events={mine,vote};f.hear(a,1000);v.at=3000;f.look(v);st=f.step(3000);
     CHECK(st.info.empty()&&st.hud.find("Asking your group to finish early: 0 of 1 agreed")==0);}
    // A player with the own choice `allow` is asked too; under the server's own rule `allow` nobody is.
    {Net s(2);s.p[1].v.rule=Rule::Allow;s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(asking(s.p[1].hud));s.vote(1);s.run(2);CHECK(s.said(0,Agreed));}
    {Net s(2);s.p[1].v.listen=false;s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(!asking(s.p[1].hud));}
}
static void members(){
    // Who leaves, finishes or whose announcement ends stops counting; who joins counts.
    {Net s(3);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(3);CHECK(!s.said(0,Agreed));s.p[2].on=false;s.run(2);CHECK(s.said(0,Agreed));}
    {Net s(3);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(1);s.p[2].v.orders.clear();s.run(2);CHECK(s.said(0,Agreed));}
    {Net s(3);s.p[2].v.orders.clear();s.run(1);s.hand(0,batch({0}));s.run(2);s.p[2].v.orders[M]={};s.run(1);s.vote(1);s.run(3);CHECK(!s.said(0,Agreed));
     CHECK(s.p[2].hud.find("Porter0 wants")==0);s.vote(2);s.run(2);CHECK(s.said(0,Agreed));}
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.p[1].on=false;s.run(2);CHECK(!s.said(0,Agreed)&&s.said(0,"Nobody else has this order any more: confirm again to finish.")&&s.hand(0,batch({0}))==Verdict::Pass);}
    // The order ends here, sharing or the connection ends, a load: the question is taken back and the permission is gone.
    for(int how=0;how<6;++how){Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(s.nonce(0)>0);
        auto& v=s.p[0].v;
        if(how==0)v.orders.clear();
        if(how==1)v.sharing=false;
        if(how==2)v.connected=false;
        if(how==3)v.loading=true;
        if(how==4)v.rule=Rule::Allow;
        if(how==5)v.rule=Rule::All;
        s.run(2);CHECK(s.nonce(0)==0&&!asking(s.p[0].hud)&&!s.said(0,Late));s.run(2);CHECK(!asking(s.p[1].hud));}
    for(int how=0;how<4;++how){Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);s.vote(1);s.run(3);CHECK(s.said(0,Agreed));
        auto& v=s.p[0].v;
        if(how==0)v.orders.clear();
        if(how==1)v.loading=true;
        if(how==2)v.rule=Rule::Allow;
        if(how==3)v.rule=Rule::All;
        s.run(1);v=view(Rule::Ask,{});s.run(1);CHECK(s.hand(0,batch({0}))==Verdict::Back);}
    // A rule set during play holds at once.
    {Net s(2,Rule::Allow);s.run(1);CHECK(s.hand(0,batch({0}))==Verdict::Pass);s.p[0].v.rule=Rule::All;CHECK(s.hand(0,batch({0}))==Verdict::Back);
     s.p[0].v.rule=Rule::Allow;CHECK(s.hand(0,batch({0}))==Verdict::Pass);}
    // Handing all of it in takes the question back.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(s.hand(0,batch({0,1,2,3,4,5}))==Verdict::Pass);s.run(2);CHECK(s.nonce(0)==0);}
    // A withdrawal lost once is said again.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);auto asked=s.kept;s.p[0].v.rule=Rule::Allow;s.tick();for(auto& k:asked)k.second.stamp=++s.stamp;s.kept=asked;s.run(4);CHECK(s.nonce(0)==0);}
}
static void wire(){
    auto answer=[](std::vector<groupevents::Event> e,const std::string& version="s-1"){groupevents::Answer a;a.read=true;a.version=version;a.events=std::move(e);return a;};
    groupevents::Event me{"caseready",int64_t(M),1,1};me.own=true;me.stamp=1;
    auto start=[&](Finish& f,std::set<int64_t> others){f.look(view(Rule::Ask,std::move(others)));f.hear(answer({me}),1000);CHECK(f.decide(batch({0}),1000)==Verdict::Back);auto st=f.step(1000);CHECK(st.say.size()==1&&st.say[0].kind=="finishask");return st.say.empty()?0:st.say[0].value;};
    auto vote=[&](int64_t nonce,uint64_t stamp,int64_t from=2){groupevents::Event e{"finishvote",int64_t(M),nonce,from,{},{1}};e.stamp=stamp;return e;};
    auto agreed=[&](Finish& f,uint64_t now,std::set<int64_t> others={2}){f.look(view(Rule::Ask,std::move(others),now));auto st=f.step(now);return told(st.info,Agreed);};
    {Finish f(100);auto n=start(f,{2});CHECK(n==101);f.hear(answer({vote(n,5)}),1500);CHECK(agreed(f,1500));}
    {Finish f(100);auto n=start(f,{2});f.hear(answer({vote(n-1,5)}),1500);CHECK(!agreed(f,1500));}
    // Taken back later: an older page cannot give it again; an older question cannot come back.
    {Finish f(100);auto n=start(f,{2,3});auto back=vote(0,9);back.data.clear();f.hear(answer({back}),1500);f.hear(answer({vote(n,5)}),1600);f.hear(answer({vote(n,9)}),1700);f.hear(answer({vote(n,5,3)}),1700);CHECK(!agreed(f,1700,{2,3}));
     f.hear(answer({vote(n,10)}),1800);CHECK(agreed(f,1800,{2,3}));}
    {Finish f(100);f.look(view(Rule::Ask,{2}));groupevents::Event e{"finishask",int64_t(M),9,2,{},{1}};e.stamp=4;f.hear(answer({e}),1000);CHECK(asking(f.step(1000).hud));
     auto off=e;off.value=0;off.data.clear();off.stamp=8;f.hear(answer({off}),1000);CHECK(!asking(f.step(1000).hud));f.hear(answer({e}),1000);CHECK(!asking(f.step(1000).hud));}
    // Malformed events of a lying peer or server.
    for(int bad=0;bad<7;++bad){Finish f(100);auto n=start(f,{2});auto v=vote(n,5);
        groupevents::Event e{"finishask",int64_t(M),9,2,{},{1}};e.stamp=6;
        if(bad==0){v.data={1,2};e.data.clear();}
        if(bad==1){v.data={1.5};e.data={64};}
        if(bad==2){v.place={1,2,3};e.place={1,2,3};}
        if(bad==3){v.key=0;e.key=0;}
        if(bad==4){v.party=0;e.party=-3;}
        if(bad==5){v.value=-n;e.value=-1;}
        if(bad==6){v.data.clear();e.data={1,1};}
        f.hear(answer({v,e}),1500);f.look(view(Rule::Ask,{2,0,-3},1500));
        auto st=f.step(1500);CHECK(!told(st.info,Agreed)&&st.hud.find("wants")==std::string::npos);}
    // A restarted server has not heard everybody yet, and an answer of the old one is nothing any more.
    {Finish f(100);auto n=start(f,{2,3});f.hear(answer({me,vote(n,5)},"t-1"),2000);f.look(view(Rule::Ask,{2},2000));CHECK(!told(f.step(2000).info,Agreed));
     f.hear(answer({vote(n,7,3)},"s-9"),2100);CHECK(!agreed(f,18000,{2,3}));
     f.hear(answer({vote(n,8,3)},"t-2"),18100);CHECK(agreed(f,18100,{2,3}));}
    // An old server: refused once, said once in the log, then everybody finishes as the game allows.
    {Net s(2);s.old=true;s.run(1);CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(2);auto posts=s.posts;s.run(20);
     CHECK(s.posts==posts&&s.hand(0,batch({0}))==Verdict::Pass);
     CHECK(std::count_if(s.p[0].log.begin(),s.p[0].log.end(),[](auto& l){return l.find("does not know")!=std::string::npos;})==1);
     s.p[0].v.rule=Rule::All;CHECK(s.hand(0,batch({0}))==Verdict::Back);}   // needs no question
    // Until this player's own number is known nothing can be counted as an answer to him.
    {Finish f(100);f.look(view(Rule::Ask,{2}));f.decide(batch({0}),1000);auto n=f.step(1000).say.at(0).value;f.hear(answer({vote(n,5)}),1500);CHECK(!agreed(f,1500));f.hear(answer({me}),1600);CHECK(agreed(f,1600));}
}
static bool has(const std::string& s,const std::string& part){return s.find(part)!=std::string::npos;}
static void dialogs(){
    using storydialog::Outcome;
    // Off by default: no dialog, the caption as before.
    {Net s(2);s.run(1);s.hand(0,batch({0,1,2}));s.run(3);CHECK(!s.dialog(0,"early")&&!s.dialog(1,"early")&&asking(s.p[1].hud));}
    // A question: the friends' dialog and the asker's wait, with their texts, rows and deadlines.
    {Net s(3);s.dialogsOn();s.run(1);CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);s.run(2);
     for(unsigned i=1;i<3;++i){auto* w=s.dialog(i,"early:ask");CHECK(w&&w->rows==std::vector<std::string>{"Agree","Decline","Later"}&&w->title.find("Porter0 wants to finish the order early: 3 cases not delivered. Agree? (")==0&&w->title.back()==')');
        CHECK(w&&w->deadline>s.now-3000&&w->deadline<=s.now+AskMs&&!w->overMenu);}
     auto* w=s.dialog(0,"early:wait");CHECK(w&&w->rows==std::vector<std::string>{"Withdraw","Keep waiting"}&&w->title.find("Waiting for your friends: 0 of 2 agreed (")==0&&!w->overMenu&&!s.dialog(0,"early:ask"));
     auto t1=w->title;s.run(5);CHECK(s.dialog(0,"early:wait")->title!=t1);   // the countdown runs
     // names and where, when the mod knows them
     for(unsigned i=1;i<3;++i){s.p[i].v.names[M]="Order 4";s.p[i].v.places[M]="Capital Knot City terminal";}s.run(1);
     CHECK(has(s.dialog(1,"early:ask")->title,"wants to finish Order 4 early: 3 cases not delivered (Capital Knot City terminal). Agree?"));
     // the question is no dialog while something else has the screen (a cutscene vote, typing)
     s.p[1].blocked=true;s.run(1);CHECK(!s.dialog(1,"early:ask"));s.p[1].blocked=false;s.run(1);CHECK(s.dialog(1,"early:ask"));
     // one agrees: the asker's wait says 1 of 2, his dialog is gone; the other declines: the question ends for all
     s.choose(1,"early:ask",0);s.run(2);CHECK(s.said(1,"You agreed to finish the order early.")&&!s.dialog(1,"early:ask"));
     CHECK(has(s.dialog(0,"early:wait")->title,"1 of 2 agreed")&&s.nonce(0)>0);
     s.choose(2,"early:ask",1);s.run(1);
     CHECK(s.said(2,"You declined to finish the order early.")&&!s.dialog(2,"early:ask"));
     s.run(3);CHECK(s.said(0,"A friend declined: your group did not agree to finish early.")&&!s.said(0,Agreed)&&s.nonce(0)==0&&!s.dialog(0,"early:wait")&&!s.dialog(1,"early:ask")&&!s.dialog(2,"early:ask"));
     CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);   // no permission: a new question can be asked once the gap is over
     s.run(12);CHECK(s.hand(0,batch({0,1,2}))==Verdict::Back);s.run(2);CHECK(s.dialog(1,"early:ask")&&s.dialog(0,"early:wait"));}
    // The decline travels as a finishvote [asker, 1]: the server keeps it, everybody sees it.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);auto nonce=s.nonce(0);s.choose(1,"early:ask",1);s.run(2);
     auto it=s.kept.find({"finishvote",int64_t(M),2});CHECK(it!=s.kept.end()&&it->second.data==(std::vector<double>{1,1})&&it->second.value==nonce);}
    // Agree on the dialog is the same as the key; nobody is asked twice.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(1,"early:ask",0);s.run(3);CHECK(s.said(0,Agreed)&&!s.dialog(1,"early:ask")&&!s.dialog(0,"early:wait"));}
    // Later: no dialog, the caption says how to bring it back; a tap brings it back; holding still agrees.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(1,"early:ask",2);s.run(1);CHECK(!s.dialog(1,"early:ask"));
     CHECK(has(s.p[1].hud,"tap it to see the question")&&s.nonce(0)>0&&!s.said(1,"You agreed to finish the order early."));
     s.run(5);CHECK(!s.dialog(1,"early:ask"));
     s.p[1].key=true;s.tick(300);s.p[1].key=false;s.tick(100);s.run(1);CHECK(s.dialog(1,"early:ask")&&!s.said(1,"You agreed to finish the order early."));   // the tap
     s.choose(1,"early:ask",0,Outcome::Later);s.run(1);CHECK(!s.dialog(1,"early:ask"));   // backing out is Later too
     s.vote(1);s.run(3);CHECK(s.said(0,Agreed));}
    // Time running out answers nothing; the question's own end closes the dialog.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(1,"early:ask",-1,Outcome::Timeout);s.run(1);CHECK(s.dialog(1,"early:ask")&&!s.said(1,"You agreed to finish the order early."));
     s.run(62);CHECK(!s.dialog(1,"early:ask")&&!s.dialog(0,"early:wait")&&s.said(0,Late));}
    // Withdraw on the asker's wait: the question is taken back, the others' dialogs close.
    {Net s(3);s.dialogsOn();s.run(1);s.hand(0,batch({0,1}));s.run(2);CHECK(s.dialog(1,"early:ask")&&s.dialog(2,"early:ask"));
     s.choose(0,"early:wait",0);s.run(3);
     CHECK(s.said(0,"You withdrew your question: your group is not asked any more.")&&s.nonce(0)==0&&!s.dialog(0,"early:wait")&&!s.dialog(1,"early:ask")&&!s.dialog(2,"early:ask"));
     CHECK(!s.said(0,Late)&&!s.said(0,Agreed)&&s.hand(0,batch({0,1}))==Verdict::Back);}   // withdrawing is no permission
    // The terminal's menu keeps the wait dialog away: the caption names the key, and holding it (not tapping it) withdraws.
    {Net s(2);s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(has(s.p[0].hud,"Hold F10 to withdraw."));
     s.p[0].key=true;s.tick(300);s.p[0].key=false;s.tick(100);s.run(1);CHECK(s.nonce(0)>0);   // a tap does nothing
     s.vote(0);s.run(4);CHECK(s.said(0,"You withdrew your question: your group is not asked any more.")&&s.nonce(0)==0&&!asking(s.p[1].hud)&&!s.said(0,Agreed));}
    // Keep waiting: the dialog goes, the question stands; asking again (the confirm) shows it again.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(0,"early:wait",1);s.run(2);
     CHECK(!s.dialog(0,"early:wait")&&s.nonce(0)>0&&asking(s.p[0].hud)&&s.dialog(1,"early:ask"));
     CHECK(s.hand(0,batch({0}))==Verdict::Back);s.run(1);CHECK(s.dialog(0,"early:wait"));
     s.choose(0,"early:wait",-1,Outcome::Later);s.run(1);CHECK(!s.dialog(0,"early:wait")&&s.nonce(0)>0);}
    // A decline that is another question's, another player's, or old is not this one's end.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);auto nonce=s.nonce(0);
     groupevents::Event e{"finishvote",int64_t(M),nonce+1,2,{},{1,1}};e.stamp=++s.stamp;s.kept[{"finishvote",int64_t(M),2}]=e;s.run(3);CHECK(s.nonce(0)==nonce&&!s.said(0,"A friend declined: your group did not agree to finish early."));
     e.value=nonce;e.data={7,1};e.stamp=++s.stamp;s.kept[{"finishvote",int64_t(M),2}]=e;s.run(3);CHECK(s.nonce(0)==nonce);
     e.data={1,1};e.stamp=++s.stamp;s.kept[{"finishvote",int64_t(M),2}]=e;s.run(3);CHECK(s.nonce(0)==0&&s.said(0,"A friend declined: your group did not agree to finish early."));}
    // The question was taken back between the dialog's last look and the player's choice: the choice answers nothing.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);auto id=s.dialog(1,"early:ask")->id;
     auto k=s.kept.find({"finishask",int64_t(M),1});groupevents::Event off=k->second;off.value=0;off.data.clear();off.stamp=++s.stamp;k->second=off;
     s.p[1].f->hear(s.answer(1),s.now);s.p[1].f->answered(id,Outcome::Row,0,s.now);s.run(3);CHECK(!s.said(1,"You agreed to finish the order early.")&&!s.said(0,Agreed));}
    // A decline is not an agreement, even when the friend later has the same number of answers as players.
    {Net s(3);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(1,"early:ask",1);s.choose(2,"early:ask",0);s.run(4);CHECK(!s.said(0,Agreed)&&s.said(0,"A friend declined: your group did not agree to finish early."));
     CHECK(s.hand(0,batch({0}))==Verdict::Back);}
    // The old wire form of a vote is still an agreement; the new one is valid, others are not.
    CHECK(world::storycases::finishValid("finishvote",10,9,{},{4})&&world::storycases::finishValid("finishvote",10,9,{},{4,1}));
    CHECK(!world::storycases::finishValid("finishvote",10,9,{},{4,0})&&!world::storycases::finishValid("finishvote",10,9,{},{4,2})&&!world::storycases::finishValid("finishvote",10,9,{},{4,1,1}));
    // This player's own decline is in the picture as an answer that is a no.
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);s.choose(1,"early:ask",1);auto pic=s.p[1].f->picture(s.now);
     CHECK(pic.answers.size()==1&&pic.answers[0].no&&pic.answers[0].to==1);
     s.run(2);auto asker=s.p[0].f->picture(s.now);bool any=false;for(auto& a:asker.answers)any=any||a.no;CHECK(any||asker.asks.empty());}
}
// The group menu's buttons: only the very question he was shown is answered.
static void replies(){
    using R=Finish::Reply;
    {Net s(3);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);const auto nonce=s.nonce(0);auto& two=*s.p[1].f;auto& three=*s.p[2].f;
     CHECK(nonce&&!two.reply(M,1,nonce+1,R::Yes,s.now)&&!two.reply(M,3,nonce,R::Yes,s.now)&&!two.reply(M2,1,nonce,R::Yes,s.now)&&!two.reply(M,1,nonce,R::Back,s.now));
     s.run(3);CHECK(!s.said(0,Agreed)&&s.dialog(1,"early:ask"));
     CHECK(two.reply(M,1,nonce,R::Yes,s.now)&&three.reply(M,1,nonce,R::Yes,s.now));s.run(4);
     CHECK(!s.dialog(1,"early:ask")&&s.said(0,Agreed)&&s.hand(0,batch({0}))==Verdict::Pass);
     CHECK(!two.reply(M,1,nonce,R::No,s.now));}                                           // it is over: the asker has his permission
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);CHECK(s.p[1].f->reply(M,1,s.nonce(0),R::No,s.now));s.run(3);CHECK(s.nonce(0)==0&&!s.said(0,Agreed));}
    {Net s(2);s.dialogsOn();s.run(1);s.hand(0,batch({0}));s.run(2);const auto nonce=s.nonce(0);auto& one=*s.p[0].f;
     CHECK(!one.reply(M,1,nonce+1,R::Back,s.now)&&s.nonce(0)==nonce&&one.reply(M,1,nonce,R::Back,s.now));
     s.run(3);CHECK(s.nonce(0)==0&&!s.dialog(0,"early:wait")&&!s.dialog(1,"early:ask")&&!one.reply(M,1,nonce,R::Back,s.now));}
}
int main(){
    replies();gate();agree(2);agree(3);timing();voters();members();wire();dialogs();
    if(failures){std::fprintf(stderr,"%u earlyfinish oracle failures\n",failures);return 1;}
    std::puts("earlyfinish: gate, question, votes, permission, lifetime and wire passed");return 0;
}
