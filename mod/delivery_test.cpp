// The terminal's delivery chain (delivery.h): the rules, and a job over a fake mission system that behaves as the static
// reading says (the evaluation lists the order completed and marks its pieces taken, the result screen's success moves it to the
// event list, the mission tick completes the order and queues its cargo for deletion, the leave's resets free the lists, the
// leave's deletion takes the pieces). Every protection has a MUTANT_DELIVERY_* build of delivery.cpp that must fail it.
#include "delivery.h"
#include "fakexbox.h"
#include <cstring>
#include <memory>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include "../common/test_support.h"
using namespace mod::delivery;

namespace {
constexpr uint64_t Order=0x372d7,Other=0x30004;
struct Bag { uint64_t ptr=0,mission=0;bool use=true,taken=false; };
// The game's mission system as the chain sees it.
struct Fake final:Game {
    // behaviour switches
    bool otherMode=false,refuseSuccess=false,deferSuccess=false,evalPartialOnly=false,builderDrops=false,otherEntry=false,partialEntry=false,takeOnlyFirst=false,
         forceComplete=false,stuckEvents=false,notReady=false,terminal=true,running=true,completed=false,queuedAlready=false;
    int framesToComplete=1;
    bool rowsQueued=false,page=false;                       // finished by its rows: queued, and the results page the game opens without a success
    unsigned units=3;uint32_t point=77;
    // the world
    std::vector<Bag> bag;
    std::vector<uint64_t> list[ListCount];
    std::vector<std::string> calls;
    Request req;bool built=false;int frames=0;int eventAge=-1;
    Fake(){for(unsigned i=0;i<3;++i)bag.push_back({0x1000+0x240ull*i,Order});}
    Bag* find(uint64_t p){for(auto& b:bag)if(b.ptr==p)return &b;return nullptr;}
    bool ready() override {return !notReady;}
    Counts counts() override {
        Counts c;c.read=true;for(unsigned i=0;i<ListCount;++i)c.n[i]=int32_t(list[i].size());
        if(stuckEvents)c.n[unsigned(List::Events)]=1;
        return c;
    }
    OrderRead order(uint64_t key) override {OrderRead o;if(key!=Order)return o;o.read=true;o.running=running;o.completed=completed;o.terminal=terminal;o.point=point;return o;}
    unsigned unitRows(uint64_t key) override {return key==Order?units:0;}
    std::vector<uint64_t> bags(uint64_t key) override {std::vector<uint64_t> out;for(auto& b:bag)if(b.use&&!b.taken&&b.mission==key)out.push_back(b.ptr);return out;}
    bool build(uint32_t pt,const std::vector<uint64_t>& given) override {
        calls.push_back("build");built=true;req=Request{};req.point=int32_t(pt);
        Entry e;e.order=Order;
        for(size_t i=0;i<given.size();++i){
            if(builderDrops&&i==given.size()-1)break;   // a piece the builder left out: the order's cargo outside the request
            Piece p;p.bag=given[i];p.id=cargoId(Order,unsigned(i));p.flags=i==0?1:0;e.pieces.push_back(p);
        }
        e.selected=!partialEntry;e.partial=partialEntry;req.entries.push_back(e);
        if(otherEntry){Entry o;o.order=Other;Piece p;p.bag=0x9000;p.flags=1;o.pieces.push_back(p);o.selected=true;req.entries.insert(req.entries.begin(),o);
                       bag.push_back({0x9000,Other});}
        return true;
    }
    Request request() override {return req;}
    bool edit(const Edit& e) override {
        for(size_t i:e.clear){req.entries[i].selected=false;req.entries[i].partial=false;}
        if(e.mine>=0)for(size_t j:e.select)req.entries[size_t(e.mine)].pieces[j].flags|=PieceSelected;
        return true;
    }
    void evaluate() override {
        calls.push_back("evaluate");
        for(auto& e:req.entries){
            if(!e.selected&&!e.partial)continue;
            bool all=true;unsigned n=0;
            for(auto& p:e.pieces){if(!p.bag)continue;if(p.flags&PieceSelected){if(!(takeOnlyFirst&&n))find(p.bag)->taken=true;++n;}else all=false;}
            if(e.selected&&all&&(!takeOnlyFirst||forceComplete))list[unsigned(List::Completed)].push_back(e.order);
        }
        // The mission system's own update already drained Completed into Events before the result screen ran
        // (0x33b59d0, live C1): the order is queued although the list still holds it.
        if(queuedAlready&&std::find(list[unsigned(List::Completed)].begin(),list[unsigned(List::Completed)].end(),Order)!=list[unsigned(List::Completed)].end()){
            list[unsigned(List::Events)].push_back(Order);eventAge=0;}
    }
    void post() override {calls.push_back("post");for(auto& b:bag)if(b.taken)b.use=false;}   // the post deletes the pieces the evaluation took
    void reset() override {calls.push_back("reset");req=Request{};}
    bool taken(uint64_t p) override {auto* b=find(p);return b&&b->taken;}
    std::vector<uint64_t> keys(List l) override {return list[unsigned(l)];}
    int success(uint64_t key) override {
        calls.push_back("success");
        auto& c=list[unsigned(List::Completed)];
        if(rowsQueued&&key==Order){rowsQueued=false;page=false;c.push_back(key);list[unsigned(List::Events)].push_back(key);eventAge=0;return 1;}   // the drain lists it once more after
        if(queuedAlready)return 0;   // already in Events (0x33a1890): both result-screen functions answer 0 and leave Completed
        if(refuseSuccess||std::find(c.begin(),c.end(),key)==c.end())return 0;
        c.erase(std::find(c.begin(),c.end(),key));
        if(deferSuccess)list[unsigned(List::Deferred)].push_back(key);
        else list[unsigned(List::Events)].push_back(key),eventAge=0;
        return otherMode?2:1;
    }
    void leaveDone() override {calls.push_back("leaveDone");list[unsigned(List::Completed)].clear();}
    void leaveDeferred() override {calls.push_back("leaveDeferred");list[unsigned(List::Deferred)].clear();}
    void leaveDelete() override {
        calls.push_back("leaveDelete");
        for(auto k:list[unsigned(List::Taken)])for(auto& b:bag)if(b.mission==k)b.use=false;
        list[unsigned(List::Taken)].clear();
    }
    // One frame of the mission system's own update: the success event completes the order and queues its cargo for deletion.
    void frame(){
        ++frames;
        if(eventAge>=0&&++eventAge>framesToComplete){
            for(auto k:list[unsigned(List::Events)]){if(k==Order)completed=true;list[unsigned(List::Taken)].push_back(k);}
            list[unsigned(List::Events)].clear();eventAge=-1;
        }
    }
    bool did(const char* c){return std::find(calls.begin(),calls.end(),c)!=calls.end();}
    unsigned live(uint64_t mission){unsigned n=0;for(auto& b:bag)n+=b.use&&b.mission==mission;return n;}
};
// Runs a job to its end: one frame at a time, the fake's own update after each.
State run(Job& j,Fake& g,uint64_t t0=1000,unsigned maxFrames=400){
    j.start(Order,t0);uint64_t now=t0;
    for(unsigned i=0;i<maxFrames&&j.state()!=State::Done&&j.state()!=State::Failed;++i){j.step(g,now);g.frame();now+=100;}
    return j.state();
}
bool says(const Job& j,const char* what){for(auto& l:j.log())if(l.find(what)!=std::string::npos)return true;return false;}
}

int main(){
    // ---- the cargo id: the order's key with the unit in bits 48..53, as the unit rows carry it
    CHECK(slotOf(cargoId(Order,5))==5&&orderOf(cargoId(Order,5))==Order&&cargoId(Order,5)>>48==5);
    CHECK(cargoId(Order,63)>>48==63&&slotOf(cargoId(Order,64))==0);
    CHECK(cargoId(0x6000000000000000ull|Order,2)==(0x6000000000000000ull|Order|(2ull<<48)));
    // ---- the save gate: all six counts below 1
    { Counts c;c.read=true;CHECK(saveOpen(c));for(unsigned i=0;i<ListCount;++i){Counts d=c;d.n[i]=1;CHECK(!saveOpen(d));}
      Counts u;CHECK(!saveOpen(u));Counts n=c;n.n[2]=-1;CHECK(saveOpen(n));
      Counts h=c;h.n[unsigned(List::Events)]=1;CHECK(!heldOpen(h));h.n[unsigned(List::Completed)]=1;CHECK(heldOpen(h)); }
    // ---- the plan of a request
    { Request r;Entry m;m.order=Order;m.selected=true;for(unsigned i=0;i<3;++i){Piece p;p.bag=0x1000+i;p.flags=i==0?1:0;m.pieces.push_back(p);}
      Entry o;o.order=Other;o.selected=true;Piece q;q.bag=0x9000;q.flags=1;o.pieces.push_back(q);
      r.entries={o,m};
      auto e=planRequest(r,Order,3,false);
      CHECK(e.run&&e.mine==1&&e.clear==std::vector<size_t>{0}&&e.select==(std::vector<size_t>{1,2})&&e.pieces==3);
      CHECK(!planRequest(r,Order,4,false).run&&planRequest(r,Order,4,false).why==Why::Elsewhere);           // a piece of the order is outside the request
      CHECK(planRequest(r,0x5555,3,false).why==Why::NoEntry);
      Request n=r;n.entries[1].selected=false;CHECK(planRequest(n,Order,3,false).why==Why::NotDeliverable);
      n.entries[1].partial=true;CHECK(planRequest(n,Order,3,false).why==Why::Partial&&planRequest(n,Order,3,true).run);
      Request gap=r;gap.entries[1].pieces[2].bag=0;CHECK(planRequest(gap,Order,2,false).pieces==2);       // a cargo slot with no piece here is no piece
      Request none=r;for(auto& p:none.entries[1].pieces)p.bag=0;CHECK(planRequest(none,Order,0,false).why==Why::NoEntry); }
    // ---- the gate before anything is called
    { Facts f;f.ready=f.orderRead=f.running=f.terminal=true;f.counts.read=true;f.unitRows=3;f.pieces=3;CHECK(decide(f)==Why::Ok);
      Facts g=f;g.on=false;CHECK(decide(g)==Why::Gate);g=f;g.ready=false;CHECK(decide(g)==Why::NotReady);g=f;g.orderRead=false;CHECK(decide(g)==Why::NoOrder);
      g=f;g.completed=true;CHECK(decide(g)==Why::AlreadyDone);g=f;g.running=false;CHECK(decide(g)==Why::NotRunning);g=f;g.terminal=false;CHECK(decide(g)==Why::NotTerminal);
      g=f;g.counts.read=false;CHECK(decide(g)==Why::Unread);g=f;g.counts.n[3]=1;CHECK(decide(g)==Why::Held);g=f;g.counts.n[5]=1;CHECK(decide(g)==Why::Held);
      g=f;g.counts.n[0]=1;CHECK(decide(g)==Why::Ok);          // the event list is the mission system's own business
      g=f;g.pieces=0;CHECK(decide(g)==Why::NoPieces);g=f;g.pieces=2;CHECK(decide(g)==Why::Missing); }
    // ---- which game delivers
    { std::vector<UnitFact> u={{0,true,true},{1,true,true},{2,false,true}};
      CHECK(choose(true,u).plan==Plan::Deliver);
      CHECK(choose(false,u).plan==Plan::Wait&&choose(true,{}).plan==Plan::Wait);
      std::vector<UnitFact> mine={{0,false,true},{1,false,true}};CHECK(choose(true,mine).plan==Plan::Local);      // nobody else delivered: the porter hands in himself
      std::vector<UnitFact> gone={{0,true,false},{1,true,true},{2,true,false}};auto c=choose(true,gone);
      CHECK(c.plan==Plan::Arrive&&c.arrive==(std::vector<uint8_t>{0,2}));                                          // the ledger delivered them: make the arrived copies
      std::vector<UnitFact> held={{0,true,true},{1,false,false}};CHECK(choose(true,held).plan==Plan::Wait);       // unit 1 is on another porter's back: not completable
      std::vector<UnitFact> mix={{0,true,false},{1,false,false}};CHECK(choose(true,mix).plan==Plan::Wait); }
    // ---- the pins are this build's bytes: one byte off refuses the chain
    { constexpr uint64_t Base=0x140000000ull;std::map<uint64_t,uint8_t> mem;
      for(auto& p:pinTable())for(size_t i=0;i<p.bytes.size();++i)mem[Base+p.rva+i]=p.bytes[i]<0?0xaa:uint8_t(p.bytes[i]);
      auto make=[&](std::map<uint64_t,uint8_t>& m){
          mod::discovery::Sampler s([&m](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},Base);
          s.sections={{Base+0x1000,0x4000000,true}};return s;};
      { auto s=make(mem);CHECK(verify(s).empty()); }
      for(auto& p:pinTable()){auto bad=mem;bad[Base+p.rva+3]^=0x40;auto s=make(bad);auto why=mod::codepins::check(s,pinTable());CHECK(!why.empty());
          auto only=mod::codepins::check(s,{p});CHECK(only.find(p.name)!=std::string::npos);}
      { auto wild=mem;for(auto& p:pinTable())for(size_t i=0;i<p.bytes.size();++i)if(p.bytes[i]<0)wild[Base+p.rva+i]=0x11;auto s=make(wild);CHECK(mod::codepins::check(s,pinTable()).empty()); }   // a displacement is not part of the pin
      CHECK(pinTable().size()==9);
      std::set<uint64_t> rvas;for(auto& p:pinTable())rvas.insert(p.rva);CHECK(rvas.size()==9); }
    // ---- the Xbox app's build: its own bytes, no LeaveDone (its steps at the leave's call, and the free they call)
    { const auto& x=pinTable("xbox");CHECK(x.size()==10&&pinTable("").size()==9&&pinTable("epic").size()==9);
      bool leave=false,call=false,fr=false;for(auto& p:x){leave|=p.rva==LeaveDone;call|=p.rva==LeaveCall;fr|=p.rva==Free;}
      CHECK(!leave&&call&&fr);
      { auto img=std::make_unique<mod::fakexbox::Image>();img->put(x);CHECK(verify(img->sampler).empty()); }
      { auto img=std::make_unique<mod::fakexbox::Image>();for(auto p:x){p.builds.clear();img->put(p);}CHECK(!verify(img->sampler).empty()); }
      // the pinned table's LeaveDone pin says by design that the Xbox build has none (an empty xbox member): refused there, never read
      for(auto& p:pinTable(""))if(p.rva==LeaveDone){
          bool marked=false;for(auto& b:p.builds)marked|=std::string(b.build)=="xbox"&&b.bytes.empty();CHECK(marked);
          auto img=std::make_unique<mod::fakexbox::Image>();CHECK(mod::codepins::compare(img->sampler,p).find("absent in this game build")!=std::string::npos);} }
    // ---- LeaveDone's steps: the data freed, the completed list's 16 bytes zeroed
    { std::map<uint64_t,uint8_t> m;const uint64_t ms=0x10000000;uint64_t data=0x7777,freed=1;unsigned frees=0;
      auto put=[&](uint64_t a,const void* p,size_t n){for(size_t i=0;i<n;++i)m[a+i]=static_cast<const uint8_t*>(p)[i];return true;};
      const int32_t head[2]={3,8};put(ms+CompletedHead,head,8);put(ms+CompletedData,&data,8);
      LeaveOps o;o.read=[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;};
      o.write=put;o.free=[&](uint64_t p){freed=p;++frees;};
      CHECK(leaveDoneSteps(o,ms)&&frees==1&&freed==0x7777);
      for(uint64_t i=0;i<16;++i)CHECK(m[ms+CompletedHead+i]==0);
      CHECK(!leaveDoneSteps(o,0x20000000)&&frees==1); }
    // ---- the chain, end to end: every piece taken, the order completed, the lists empty, the cargo gone
    { Fake g;Job j;CHECK(run(j,g)==State::Done);
      CHECK(g.calls.size()>=6&&g.calls[0]=="build"&&g.calls[1]=="evaluate"&&g.calls[2]=="post"&&g.calls[3]=="reset"&&g.calls[4]=="success");
      CHECK(g.completed&&saveOpen(g.counts())&&g.live(Order)==0&&g.did("leaveDelete"));
      CHECK(j.chainRan()&&says(j,"done"));
      // the order id and the point are the order's, the request was reset once built and once after the post
      CHECK(g.req.entries.empty()); }
    // By its rows: no piece here, no request, the success asked for (no page opens), the lists empty so that the game saves again.
    { Fake g;g.bag.clear();Job j;bool asked=false;
      auto drive=[&](Job::Rows rows){j.start(Order,1000,std::move(rows));uint64_t now=1000;
          for(int i=0;i<400&&j.state()!=State::Done&&j.state()!=State::Failed;++i){j.step(g,now);g.frame();now+=100;}return j.state();};
      CHECK(drive([&](std::string&){asked=true;g.rowsQueued=g.page=true;return true;})==State::Done);
      CHECK(asked&&g.completed&&!g.page&&saveOpen(g.counts())&&!g.did("build")&&!g.did("evaluate")&&!g.did("post"));
      // a piece or two here, fewer than the order has: the rows are asked all the same, and what is here goes first
      g=Fake{};g.bag.resize(1);
      CHECK(drive([&](std::string&){g.bag[0].use=false;g.rowsQueued=true;return true;})==State::Done&&g.live(Order)==0);
      // a refusal is told, and nothing was asked of the game
      g=Fake{};g.bag.clear();CHECK(drive([](std::string& why){why="not in progress";return false;})==State::Failed);
      CHECK(says(j,"not in progress")&&!g.did("success"));
      // at another delivery's lists the rows wait too
      g=Fake{};g.bag.clear();g.list[unsigned(List::Deferred)].push_back(Other);asked=false;
      CHECK(drive([&](std::string&){asked=true;return true;})==State::Failed&&!asked);
      // the next start without rows is the chain again
      g=Fake{};CHECK(run(j,g)==State::Done&&g.did("evaluate")); }
    // The other game mode's success.
    { Fake g;g.otherMode=true;Job j;CHECK(run(j,g)==State::Done&&g.completed&&saveOpen(g.counts())); }
    // The result-screen success answers 0 when the mission system already queued the order (live C1, order 120):
    // the order still completes, so only the order's completed state may classify it, never the return value.
    { Fake g;g.queuedAlready=true;Job j;CHECK(run(j,g)==State::Done&&g.completed&&saveOpen(g.counts())&&g.live(Order)==0);
      CHECK(says(j,"already queued")&&says(j,"completed in this game")&&!says(j,"the game refused the order's success")); }
    // The mission update is slow: the job waits for the completion, then the deletion (never before it).
    { Fake g;g.framesToComplete=12;Job j;CHECK(run(j,g)==State::Done&&g.live(Order)==0);
      size_t del=0,suc=0;for(size_t i=0;i<g.calls.size();++i){if(g.calls[i]=="leaveDelete")del=i;if(g.calls[i]=="success")suc=i;}CHECK(del>suc); }
    // The order never completes: the lists are still emptied and the job says why.
    { Fake g;g.framesToComplete=100000;Job j;CHECK(run(j,g,1000,400)==State::Failed&&j.why()==Why::NotCompleted&&says(j,"did not report completed")&&g.live(Order)==0); }
    // ---- another delivery is held open at a terminal: wait, then run; give up after the held time
    { Fake g;g.list[unsigned(List::Completed)].push_back(Other);Job j;j.start(Order,1000);j.step(g,1100);
      CHECK(j.state()==State::Waiting&&g.calls.empty());
      g.list[unsigned(List::Completed)].clear();for(int i=0;i<100&&j.state()!=State::Done&&j.state()!=State::Failed;++i){j.step(g,1200+100*i);g.frame();}
      CHECK(j.state()==State::Done);
      Fake h;h.list[unsigned(List::Taken)].push_back(Other);Job k;k.start(Order,1000);k.step(h,2000);CHECK(k.state()==State::Waiting);
      k.step(h,12000);CHECK(k.state()==State::Failed&&k.why()==Why::Held&&h.calls.empty()); }
    { Fake g;g.notReady=true;Job j;j.start(Order,1000);j.step(g,1500);CHECK(j.state()==State::Waiting);j.step(g,12000);CHECK(j.state()==State::Failed&&j.why()==Why::NotReady); }
    // ---- refusals change nothing
    { Fake g;g.running=false;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::NotRunning&&g.calls.empty()); }
    { Fake g;g.completed=true;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::AlreadyDone&&g.calls.empty()); }
    { Fake g;g.terminal=false;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::NotTerminal&&g.calls.empty()); }
    { Fake g;g.units=4;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::Missing&&g.calls.empty()); }       // a unit with no arrived copy yet
    { Fake g;g.builderDrops=true;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::Elsewhere&&!g.did("evaluate")&&!g.did("leaveDelete")&&g.live(Order)==3&&g.did("reset")); }
    { Fake g;g.partialEntry=true;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::Partial&&!g.did("evaluate")&&g.live(Order)==3); }
    // Another order's selected entry never runs: its cargo stays.
    { Fake g;g.otherEntry=true;Job j;CHECK(run(j,g)==State::Done&&g.live(Other)==1&&!g.bag.back().taken&&g.live(Order)==0); }
    // ---- the game's own answers
    // The success is refused: the completed list is still emptied (the terminal's leave), the job fails, the order stays open.
    { Fake g;g.refuseSuccess=true;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::NoSuccess&&!g.completed&&g.list[unsigned(List::Completed)].empty()&&saveOpen(g.counts())); }
    // A partial delivery (allowed): the pieces are taken, the order is not listed completed, no success is asked.
    { Fake g;g.partialEntry=true;Config c;c.allowPartial=true;Job j(c);CHECK(run(j,g)==State::Failed&&j.why()==Why::NotCompleted&&!g.did("success")&&g.did("evaluate")); }
    // The success is deferred by the game: it stays in the deferred list (dropping it would lose the completion), the job says so.
    { Fake g;g.deferSuccess=true;Job j;CHECK(run(j,g)==State::Failed&&!g.did("leaveDeferred")&&g.list[unsigned(List::Deferred)]==std::vector<uint64_t>{Order}&&says(j,"deferred")); }
    // Other orders' entries in the completed or deferred list are the game's: not freed.
    { Fake g;Job j;j.start(Order,1000);uint64_t now=1000;for(int i=0;i<3;++i){j.step(g,now);g.frame();now+=100;}
      g.list[unsigned(List::Completed)].push_back(Other);for(int i=0;i<60&&j.state()!=State::Failed&&j.state()!=State::Done;++i){j.step(g,now);g.frame();now+=100;}
      CHECK(j.state()==State::Failed&&j.why()==Why::CountsHeld&&g.list[unsigned(List::Completed)]==std::vector<uint64_t>{Other}&&says(j,"another order")); }
    // The leave's deletion deletes every piece of every order in the taken list: never while a piece of the order is left in the world.
    { Fake g;g.takeOnlyFirst=true;g.forceComplete=true;Job j;run(j,g);
      CHECK(j.state()==State::Failed&&j.why()==Why::NotTaken&&!g.did("leaveDelete")&&g.live(Order)==2&&g.bag[0].taken&&says(j,"remain")); }
    // The counts: any list left above 0 means saves stay blocked, so the job does not say it is done.
    { Fake g;g.stuckEvents=true;Job j;CHECK(run(j,g)==State::Failed&&j.why()==Why::CountsHeld&&!saveOpen(g.counts())&&g.completed); }
    // ---- the lab's job: refuses a second start and reports its state (the native game does not exist here)
    { mod::discovery::Sampler s([](uint64_t,void*,size_t){return false;},0x140000000ull);std::string why;
      Lab l;CHECK(!l.start(s,Order,1,&why)&&!why.empty()&&!l.active()&&l.status()=="no delivery"); }
    if(!failures)std::puts("terminal delivery checks passed");
    return failures?1:0;
}
