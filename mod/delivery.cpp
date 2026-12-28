#include "delivery.h"
#include "cargo.h"
#include "codepins.h"
#include "orders.h"
#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::delivery {
const char* whyText(Why w){
    switch(w){
        case Why::Ok:return "ok";
        case Why::Gate:return "terminal delivery is off";
        case Why::NotReady:return "the mission system is not there";
        case Why::NoOrder:return "no such order";
        case Why::NotRunning:return "the order is not under way";
        case Why::AlreadyDone:return "the order is completed already";
        case Why::NotTerminal:return "the order has no delivery point (a scene of its own takes its cargo)";
        case Why::NoPieces:return "the order has no piece in this world";
        case Why::Missing:return "a unit of the order has no piece here yet";
        case Why::Held:return "the game holds another delivery open (a terminal)";
        case Why::NoEntry:return "the builder made no entry for the order";
        case Why::Elsewhere:return "more of the order's cargo lies outside the request (its completion would delete it)";
        case Why::NotDeliverable:return "the game does not take these pieces for the order here";
        case Why::Partial:return "only a partial delivery is possible";
        case Why::NotTaken:return "the evaluation did not take every piece";
        case Why::NoSuccess:return "the game refused the order's success";
        case Why::NotCompleted:return "the order did not complete";
        case Why::Deferred:return "the order's success is deferred by the game";
        case Why::CountsHeld:return "the mission system's lists did not empty (autosaves would stay blocked)";
        case Why::Fault:return "a call did not run";
        case Why::Unread:return "the mission system's lists are unreadable";
        case Why::Timeout:return "timed out";
    }
    return "?";
}
// ---- the rules ----------------------------------------------------------------------------------------------------------
Edit planRequest(const Request& r,uint64_t order,unsigned world,bool allowPartial){
    Edit e;int mine=-1;unsigned have=0;
    for(size_t i=0;i<r.entries.size();++i){
        const Entry& x=r.entries[i];unsigned n=0;
        for(auto& p:x.pieces)if(p.bag)++n;
        if(mine<0&&x.order==order&&n){mine=int(i);have=n;continue;}
#ifndef MUTANT_DELIVERY_OTHERS
        if(x.selected||x.partial)e.clear.push_back(i);   // another order's delivery is never run here
#endif
    }
    if(mine<0){e.why=Why::NoEntry;return e;}
    e.mine=mine;e.pieces=have;const Entry& m=r.entries[size_t(mine)];
#ifndef MUTANT_DELIVERY_ELSEWHERE
    if(world>have){e.why=Why::Elsewhere;return e;}
#endif
    if(!m.selected){
#ifndef MUTANT_DELIVERY_PARTIAL
        if(!m.partial){e.why=Why::NotDeliverable;return e;}
        if(!allowPartial){e.why=Why::Partial;return e;}
#endif
    }
    for(size_t j=0;j<m.pieces.size();++j)if(m.pieces[j].bag&&!(m.pieces[j].flags&PieceSelected))e.select.push_back(j);
    e.run=true;return e;
}
Why decide(const Facts& f){
    if(!f.on)return Why::Gate;
    if(!f.ready)return Why::NotReady;
    if(!f.orderRead)return Why::NoOrder;
    if(f.completed)return Why::AlreadyDone;
    if(!f.running)return Why::NotRunning;
    if(!f.terminal)return Why::NotTerminal;
    if(!f.counts.read)return Why::Unread;
#ifndef MUTANT_DELIVERY_HELD
    if(heldOpen(f.counts))return Why::Held;
#endif
    if(f.byRows)return Why::Ok;
    if(!f.pieces)return Why::NoPieces;
#ifndef MUTANT_DELIVERY_MISSING
    if(f.unitRows>f.pieces)return Why::Missing;
#endif
    return Why::Ok;
}
Choice choose(bool running,const std::vector<UnitFact>& units){
    Choice c;if(!running||units.empty())return c;
    bool other=false;
    for(auto& u:units){
        other=other||u.deliveredByOther;
        if(u.here)continue;
#ifndef MUTANT_DELIVERY_CHOOSE_ANY
        if(!u.deliveredByOther)return Choice{};   // held by another porter, lying elsewhere, stored: the order cannot be completed now
#endif
        c.arrive.push_back(u.unit);
    }
    if(!c.arrive.empty()){c.plan=Plan::Arrive;return c;}
    c.plan=other?Plan::Deliver:Plan::Local;return c;
}
// ---- the job ------------------------------------------------------------------------------------------------------------
namespace {
std::string hex(uint64_t v){std::ostringstream o;o<<std::hex<<v;return o.str();}
bool has(const std::vector<uint64_t>& v,uint64_t k){return std::find(v.begin(),v.end(),k)!=v.end();}
// Every key in the list is this order's: the leave's resets free the whole list, so a list with another order's entry is left to the game.
bool onlyOurs(const std::vector<uint64_t>& v,uint64_t k){
#ifdef MUTANT_DELIVERY_LEAVE_FOREIGN
    (void)k;(void)v;return true;
#else
    return std::all_of(v.begin(),v.end(),[k](uint64_t x){return x==k;});
#endif
}
std::string countsText(const Counts& c){std::ostringstream o;o<<"counts";for(unsigned i=0;i<ListCount;++i)o<<' '<<c.n[i];return o.str();}
}
void Job::start(uint64_t order,uint64_t now,Rows rows){
    rows_=std::move(rows);order_=order;since_=phase_=now;state_=State::Waiting;why_=Why::Ok;ran_=incomplete_=deleted_=successZero_=false;log_.clear();
}
void Job::success(Game& g){
    int mode=g.success(order_);
    if(mode) say(std::string("DELIVERY the order's success queued (")+(mode==1?"result screen":"other mode")+")");
    else{
        // 0 is not proof of a refusal: both result-screen success functions answer 0 when the order is already
        // queued for completion (the guard 0x33b0bc0 ends in 0x33a1890, which finds the key in the released or
        // event list) or the order record is absent. The live C1 run (order 120) completed with a 0 returned.
        // Only the order's own completed state is strong positive readback, so Completing decides; a genuine
        // refusal still fails there when the order never reports completed.
#ifndef MUTANT_DELIVERY_SUCCESS_ZERO_REFUSED
        successZero_=true;
        if(has(g.keys(List::Events),order_))say("DELIVERY the order's success is already queued by the game");
        else say("DELIVERY the result screen did not take the order's success; waiting for the order's own state");
#else
        incomplete_=true;if(why_==Why::Ok)why_=Why::NoSuccess;say("DELIVERY the game refused the order's success");
#endif
    }
}
// The order's cases are not all in this world: its rows are marked and its completion queued (rows_), then the result screen's
// success, as after an evaluation. Without that call the game opens its results page by itself, wherever the player is.
void Job::byRows(Game& g,uint64_t now){
    std::string why;
    if(!rows_(why))return fail(Why::Fault,"DELIVERY refused by the order's rows: "+why);
    ran_=true;say("DELIVERY order "+hex(order_)+" by its rows");
#ifndef MUTANT_DELIVERY_ROWS_NO_SUCCESS
    success(g);
#endif
    leaves(g,false);
    state_=State::Completing;phase_=now;
}
void Job::chain(Game& g,const OrderRead& o,uint64_t now){
    const std::vector<uint64_t> bags=g.bags(order_);
    if(!g.build(o.point,bags)){g.reset();return fail(Why::Fault,"DELIVERY the request builder did not run");}
    const Request rq=g.request();
    const Edit e=planRequest(rq,order_,unsigned(bags.size()),cfg_.allowPartial);
    if(!e.run){g.edit(e);g.reset();return fail(e.why,std::string("DELIVERY refused before the evaluation: ")+whyText(e.why));}
    if(!g.edit(e)){g.reset();return fail(Why::Fault,"DELIVERY the request could not be edited");}
    {std::ostringstream s;s<<"DELIVERY order "<<hex(order_)<<" at point "<<o.point<<": "<<rq.entries.size()<<" entr"<<(rq.entries.size()==1?"y":"ies")<<", "<<e.clear.size()
                           <<" of another order taken out, "<<e.pieces<<" piece(s), "<<e.select.size()<<" selected here";say(s.str());}
    g.evaluate();
    unsigned took=0;for(auto b:bags)if(g.taken(b))++took;
    g.post();
#ifndef MUTANT_DELIVERY_NO_RESET
    g.reset();
#endif
    ran_=true;
#ifndef MUTANT_DELIVERY_NOT_TAKEN
    if(took!=bags.size()){incomplete_=true;why_=Why::NotTaken;say("DELIVERY the evaluation took "+std::to_string(took)+" of "+std::to_string(bags.size())+" piece(s)");}
#else
    (void)took;
#endif
    const auto completed=g.keys(List::Completed);
#ifdef MUTANT_DELIVERY_SUCCESS_ALWAYS
    const bool listed=true;
#else
    const bool listed=has(completed,order_);
#endif
    if(listed){
        success(g);
    }else{incomplete_=true;if(why_==Why::Ok)why_=Why::NotCompleted;say("DELIVERY the evaluation did not list the order as completed");}
    leaves(g,false);
    state_=incomplete_?State::Settling:State::Completing;phase_=now;
}
// The terminal's leave in three parts. The completed list and the deferred list are emptied only when every entry is this order's
// (the deferred list holds an order's success the game put off: dropping it would lose the completion, so it is left to the game);
// the deletion of the pieces taken runs only when the order's completion queued its key and no piece of the order is left in the
// world (it deletes every piece of every order in that list).
void Job::leaves(Game& g,bool deletion){
    const Counts c=g.counts();
#ifndef MUTANT_DELIVERY_NO_LEAVE
    if(c.of(List::Completed)>0){auto k=g.keys(List::Completed);if(onlyOurs(k,order_))g.leaveDone();else say("DELIVERY the completed list holds another order: left to the game");}
    if(c.of(List::Deferred)>0){
        auto k=g.keys(List::Deferred);
        if(has(k,order_)){if(why_==Why::Ok)why_=Why::Deferred;if(!deferredNoted_)say("DELIVERY the order's success is deferred by the game: left in its list");deferredNoted_=true;}
        else if(onlyOurs(k,order_)||k.empty())g.leaveDeferred();
        else say("DELIVERY the deferred list holds another order: left to the game");
    }
#endif
    if(!deletion||deleted_||c.of(List::Taken)<1)return;
    const auto k=g.keys(List::Taken);
#ifndef MUTANT_DELIVERY_DELETE_EARLY
    if(!g.bags(order_).empty()){if(!keptNoted_)say("DELIVERY pieces of the order remain in the world: the leave's deletion is not run");keptNoted_=true;return;}
#endif
    if(!onlyOurs(k,order_)){say("DELIVERY the taken list holds another order: left to the game");return;}
    g.leaveDelete();deleted_=true;say("DELIVERY the pieces taken are deleted (the terminal's leave)");
}
void Job::settle(Game& g,uint64_t now){
    leaves(g,true);
    const Counts c=g.counts();
    if(saveOpen(c)){
        const bool bad=incomplete_||why_==Why::Deferred;
        if(bad)state_=State::Failed,say(std::string("DELIVERY ended with the lists empty, but the order is not done: ")+whyText(why_));
        else state_=State::Done,say("DELIVERY done: the order is completed and "+countsText(c)+" (saves open)");
        return;
    }
    if(now-phase_>=cfg_.countsMs){
#ifndef MUTANT_DELIVERY_COUNTS_IGNORED
        fail(why_==Why::Ok?Why::CountsHeld:why_,"DELIVERY the lists did not empty: "+countsText(c)+" (autosaves stay blocked until they do)");
#else
        state_=State::Done;
#endif
    }
}
State Job::step(Game& g,uint64_t now){
    switch(state_){
        case State::Waiting:{
            Facts f;f.on=cfg_.on;f.ready=g.ready();f.byRows=bool(rows_);OrderRead o;
            if(f.ready){
                f.counts=g.counts();o=g.order(order_);
                f.orderRead=o.read;f.running=o.running;f.completed=o.completed;f.terminal=o.terminal;
                f.unitRows=g.unitRows(order_);f.pieces=unsigned(g.bags(order_).size());
            }
            const Why w=decide(f);
            if(w==Why::Held||w==Why::NotReady){
                if(now-since_>=cfg_.heldMs)fail(w,std::string("DELIVERY gave up waiting: ")+whyText(w));
                return state_;
            }
            if(w!=Why::Ok){fail(w,std::string("DELIVERY refused: ")+whyText(w));return state_;}
            if(rows_)byRows(g,now);else chain(g,o,now);
            return state_;}
        case State::Completing:{
            const OrderRead o=g.order(order_);
            if(o.read&&o.completed){say("DELIVERY the order is completed in this game");state_=State::Settling;phase_=now;}
            else if(now-phase_>=cfg_.completeMs){
                incomplete_=true;
                if(why_==Why::Ok)why_=successZero_?Why::NoSuccess:Why::NotCompleted;
                say(successZero_?"DELIVERY the order did not complete after the result screen's success returned 0":"DELIVERY the order did not report completed in time");
                state_=State::Settling;phase_=now;}
            else leaves(g,false);
            return state_;}
        case State::Settling:settle(g,now);return state_;
        default:return state_;
    }
}
// ---- the game ------------------------------------------------------------------------------------------------------------
namespace {
using codepins::Pin;
// The first bytes of every function the chain calls (rip displacements wild): refuses the whole chain when any differs.
const std::vector<Pin>& pins(){
    static const std::vector<Pin> t={
        {"terminal delivery request builder",Build,{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x90,0x08,0xff,0xff,0xb8,0x70,0xf8,0x00,0x00,0xe8,-1,-1,-1,-1},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x70,0x06,0xff,0xff,0xb8,0x90,0xfa,0x00,0x00,0xe8,-1,-1,-1,-1}}}},
        {"delivery evaluation",Eval,{0x4c,0x8b,0xdc,0x56,0x48,0x81,0xec,0x30,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xd8,0x00,0x00,0x00,0x48,0x8b,0x05},
         {{"xbox",{0x4c,0x8b,0xdc,0x55,0x48,0x8d,0x6c,0x24,0x80,0x48,0x81,0xec,0x80,0x01,0x00,0x00,0xc4,0xc1,0x78,0x29,0x73,0xc8,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}},
        {"delivery post",Post,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x72,0x10,0x48,0x63,0x42,0x08,0x4c,0x89,0x74,0x24,0x48,0x4c,0x89,0x7c,0x24,0x50,0x4c,0x8b,0xfa,0x4c,0x8d,0x34},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x48,0x48}}}},
        {"delivery request reset",Reset,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x69,0x10,0x45,0x33,0xf6,0x48,0x8b,0xd9,0x41}},
        {"result screen order success",Success,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0xc2,0xbf,0x00,0x00,0x00,0x00,0x48,0xc1,0xe8,0x3e,0x8b,0xef},
         // The Xbox app's build: the same success on the mission system it loads itself (its other global, the same object).
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x35,-1,-1,-1,-1,0x48,0x8b,0xc2,0x48,0xc1,0xe8,0x3e}}}},
        {"result screen order success, other mode",SuccessOther+5,{0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8b,0xc2,0xbb},
         {{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8b,0x2d,-1}}}},
        {"leave: completed orders",LeaveDone,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x89,0x28,0x15,0x08,0x00,0xe8,-1,-1,-1,-1,0x33,0xc0,0x48,0x89,0x83,0x20,0x15,0x08,0x00},
         {{"xbox",{}}}},   // inlined in the Xbox leave (xboxPins)
        {"leave: deferred orders",LeaveDeferred,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x89,0x38,0x15,0x08,0x00,0xe8,-1,-1,-1,-1,0x33,0xc0,0x48,0x89,0x83,0x30,0x15,0x08,0x00}},
        {"leave: pieces taken deleted",LeaveDelete,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20,0x48,0x63,0x81,0x40,0x15,0x08,0x00,0x45,0x33,0xff,0x48,0x8b,0x99},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x48,0x15,0x08,0x00,0x48,0x8b,0xf1,0x48,0x63,0x81,0x40,0x15,0x08,0x00}}}},
    };
    return t;
}
// The Xbox app's build: no LeaveDone function (inlined in its leave): the inlined steps at the pinned leave's call of it and
// the allocator's free they call, instead of its pin.
const std::vector<Pin>& xboxPins(){
    static const std::vector<Pin> t=[]{
        std::vector<Pin> v;
        for(const auto& p:pins())if(p.rva!=LeaveDone)v.push_back(p);
        v.push_back({"leave: completed orders (inlined in the leave)",LeaveCall,{0xe8,-1,-1,-1,-1},
            {{"xbox",{0x48,0x8b,0x1d,-1,-1,-1,-1,0x48,0x8b,0x8b,0x28,0x15,0x08,0x00,0xe8,-1,-1,-1,-1,0x33,0xf6,0x48,0x89,0xb3,0x20,0x15,0x08,0x00,0x48,0x89,0xb3,0x28,0x15,0x08,0x00}}}});
        v.push_back({"allocator free",Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1},
            {{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1}}}});
        return v;}();
    return t;
}
codepins::Once checked;
}
const std::vector<codepins::Pin>& pinTable(const std::string& build){
#ifndef MUTANT_DELIVERY_XBOX_PINNED_TABLE
    return build=="xbox"?xboxPins():pins();
#else
    (void)build;return pins();
#endif
}
std::string verify(const discovery::Sampler& s){return checked.verify(s,pinTable(codepins::buildName(s)));}
const std::vector<codepins::Pin>& pinTable(){return pins();}
bool leaveDoneSteps(const LeaveOps& o,uint64_t ms){
    uint64_t data=0;
    if(!ms||!o.read(ms+CompletedData,&data,8))return false;
    o.free(data);
    const uint64_t zero[2]={0,0};
#ifndef MUTANT_DELIVERY_LEAVE_HALF
    o.write(ms+CompletedHead,zero,16);
#else
    o.write(ms+CompletedHead,zero,8);
#endif
    return true;
}
#ifdef _WIN32
namespace {
using FnBuild=void(*)(uint64_t,int32_t,void*,int32_t,void*);
using FnEval=void(*)(uint64_t,void*,uint8_t);
using FnPost=void(*)(uint64_t,void*);
using FnReset=void(*)(void*);
using FnSuccess=uint8_t(*)(uint64_t,uint64_t,uint8_t,uint8_t);
using FnMs=void(*)(uint64_t);
struct PieceList { int32_t n=0,cap=0;uint64_t* data=nullptr; };
class Native final:public Game {
public:
    explicit Native(discovery::Sampler& s):s_(s),base_(s.base){}
    bool ready() override {return system()&&delivery();}
    Counts counts() override {
        Counts c;const uint64_t ms=system();if(!ms)return c;
        c.read=true;
        for(unsigned i=0;i<ListCount;++i)if(!s_.read(ms+game::DSMissionSystem::Lists+game::DSMissionSystem::ListStride*i,&c.n[i],4))c.read=false;
        return c;
    }
    OrderRead order(uint64_t key) override {
        OrderRead o;const auto table=orders::readTable(s_,base_);
        for(int32_t i=0;i<table.count&&table.ok;++i){
            const uint8_t* e=table.record(i);uint64_t id=0,res=0;std::memcpy(&id,e+OrderKey,8);if(id!=key)continue;
            uint16_t state=0;std::memcpy(&state,e+OrderState,2);std::memcpy(&res,e,8);
            o.read=true;o.running=state==orders::Progress;o.completed=e[OrderResult]==orders::Completed;
            o.terminal=point(res,o.point);return o;
        }
        return o;
    }
    unsigned unitRows(uint64_t key) override {unsigned n=0;for(auto& u:orders::readUnits(s_,base_))if(u.mission==key)++n;return n;}
    std::vector<uint64_t> bags(uint64_t key) override {
        std::vector<uint64_t> out;uint64_t mgr=0;
        if(!s_.read(base_+game::DSBaggage2Manager::Slot,&mgr,8)||!mgr)return out;
        for(auto& r:cargo::readRecords(s_,mgr,base_+game::DSBaggage2Manager::Vtable,cargo::MaxRecords))
            if(r.mission==key&&!(r.flags&BagDelivered))out.push_back(mgr+game::DSBaggage2Manager::Records+uint64_t(r.index)*game::DSBaggage2Manager::RecordStride);
        return out;
    }
    bool build(uint32_t point,const std::vector<uint64_t>& bags) override {
        const uint64_t d=delivery();if(!d||bags.empty()||bags.size()>MaxPieces)return false;
        std::memset(req_,0,sizeof req_);list_=bags;
        reinterpret_cast<FnReset>(base_+Reset)(req_);
        PieceList l;l.n=l.cap=int32_t(list_.size());l.data=list_.data();
        reinterpret_cast<FnBuild>(base_+Build)(d,0,&l,int32_t(point),req_);
        return true;
    }
    Request request() override {
        Request r;entries_.clear();int32_t n=0;uint64_t ent=0;
        r.point=readAt<int32_t>(reinterpret_cast<uint64_t>(req_)+ReqPoint,-1);
        n=readAt<int32_t>(reinterpret_cast<uint64_t>(req_)+ReqCount,0);ent=readAt<uint64_t>(reinterpret_cast<uint64_t>(req_)+ReqEntries,0);
        for(int32_t i=0;i<n&&unsigned(i)<MaxEntries&&ent;++i){
            Entry e;const uint64_t at=ent+EntryStride*uint64_t(i);EntryAt a;a.entry=at;
            e.order=readAt<uint64_t>(at+EntryKey,0);e.selected=readAt<uint8_t>(at+EntrySelected,0)!=0;e.partial=readAt<uint8_t>(at+EntryPartial,0)!=0;
            const int32_t pn=readAt<int32_t>(at+EntryPieceCount,0);const uint64_t pp=readAt<uint64_t>(at+EntryPieces,0);
            for(int32_t j=0;j<pn&&unsigned(j)<MaxPieces&&pp;++j){
                const uint64_t row=pp+PieceStride*uint64_t(j);Piece p;
                p.bag=readAt<uint64_t>(row+PieceBag,0);p.flags=readAt<uint8_t>(row+PieceFlags,0);
                if(p.bag)p.id=readAt<uint64_t>(p.bag+game::DSBaggage2::Handle,0);
                e.pieces.push_back(p);a.rows.push_back(row);
            }
            r.entries.push_back(e);entries_.push_back(a);
        }
        return r;
    }
    bool edit(const Edit& e) override {
        bool ok=true;
        for(size_t i:e.clear)if(i<entries_.size()){const uint8_t zero=0;ok=put(entries_[i].entry+EntrySelected,&zero,1)&&put(entries_[i].entry+EntryPartial,&zero,1)&&ok;}
        if(e.mine>=0&&size_t(e.mine)<entries_.size())
            for(size_t j:e.select)if(j<entries_[size_t(e.mine)].rows.size()){
                const uint64_t at=entries_[size_t(e.mine)].rows[j]+PieceFlags;uint8_t f=readAt<uint8_t>(at,0);f=uint8_t(f|PieceSelected);ok=put(at,&f,1)&&ok;}
        return ok;
    }
    void evaluate() override {reinterpret_cast<FnEval>(base_+Eval)(delivery(),req_,0);}
    void post() override {reinterpret_cast<FnPost>(base_+Post)(delivery(),req_);}
    void reset() override {reinterpret_cast<FnReset>(base_+Reset)(req_);}
    bool taken(uint64_t bag) override {return (readAt<uint32_t>(bag+game::DSBaggage2::Flags,0)&BagDelivered)!=0;}
    std::vector<uint64_t> keys(List l) override {
        std::vector<uint64_t> out;const uint64_t ms=system();if(!ms)return out;
        const uint64_t head=ms+game::DSMissionSystem::Lists+game::DSMissionSystem::ListStride*unsigned(l);
        const int32_t n=readAt<int32_t>(head,0);const uint64_t data=readAt<uint64_t>(head+8,0);
        const unsigned stride=(l==List::Completed||l==List::Taken)?8:16;
        for(int32_t i=0;i<n&&i<256&&data;++i)out.push_back(readAt<uint64_t>(data+uint64_t(stride)*uint64_t(i),0));
        return out;
    }
    int success(uint64_t key) override {
        const uint64_t ms=system();if(!ms)return 0;
        if(reinterpret_cast<FnSuccess>(base_+Success)(ms,key,0,0))return 1;
        return reinterpret_cast<FnSuccess>(base_+SuccessOther)(ms,key,0,0)?2:0;
    }
    void leaveDone() override {
        const uint64_t ms=system();if(!ms)return;
        if(codepins::buildName(s_)!="xbox"){reinterpret_cast<FnMs>(base_+LeaveDone)(ms);return;}
        LeaveOps o;
        o.read=[this](uint64_t a,void* p,size_t n){return s_.read(a,p,n);};
        o.write=[this](uint64_t a,const void* p,size_t n){return put(a,p,n);};
        o.free=[this](uint64_t p){reinterpret_cast<FnMs>(base_+Free)(p);};
        leaveDoneSteps(o,ms);
    }
    void leaveDeferred() override {if(auto ms=system())reinterpret_cast<FnMs>(base_+LeaveDeferred)(ms);}
    void leaveDelete() override {if(auto ms=system())reinterpret_cast<FnMs>(base_+LeaveDelete)(ms);}
private:
    template<class T> T readAt(uint64_t at,T dflt){T v{};return at&&s_.read(at,&v,sizeof v)?v:dflt;}
    uint64_t system(){return readAt<uint64_t>(base_+game::DSMissionSystem::Slot,0);}
    uint64_t delivery(){const uint64_t ms=system();return ms?readAt<uint64_t>(ms+game::DSMissionSystem::Delivery,0):0;}
    // Writes into the game's heap (the request the builder allocated): a committed, writable page only.
    bool put(uint64_t at,const void* in,size_t n){
        MEMORY_BASIC_INFORMATION m{};
        if(!at||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT||!(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)))return false;
        if(at+n>reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize)return false;
        std::memcpy(reinterpret_cast<void*>(at),in,n);return true;
    }
    // The order's delivery point id, asked of the order's resource the way the builder asks (0x33bd3b0): its destination's point id.
    // Only a resource class whose destination getter is one of the three known ones is asked.
    bool point(uint64_t res,uint32_t& out){
        uint64_t vt=0,get=0,obj=0,vt2=0,slot=0;
        if(!res||!s_.read(res,&vt,8)||!vt||!s_.region(vt,0x1b0,true)||!s_.read(vt+ResourceDestination,&get,8))return false;
        bool known=false;for(uint64_t k:DestinationGetters)known=known||get==base_+k;
        if(!known)return false;
        obj=reinterpret_cast<uint64_t(*)(uint64_t)>(get)(res);
        if(!obj||!s_.read(obj,&vt2,8)||!vt2||!s_.region(vt2,0x98,true)||!s_.read(vt2+PointIdSlot,&slot,8)||!s_.region(slot,1))return false;
        out=reinterpret_cast<uint32_t(*)(uint64_t)>(slot)(obj);return true;
    }
    struct EntryAt { uint64_t entry=0;std::vector<uint64_t> rows; };
    discovery::Sampler& s_;mod::ImageBase base_;alignas(16) uint8_t req_[RequestBytes]{};std::vector<uint64_t> list_;std::vector<EntryAt> entries_;
};
}
std::unique_ptr<Game> nativeGame(discovery::Sampler& s,std::string* why){
    const auto bad=verify(s);
    if(!bad.empty()){if(why)*why=bad;return nullptr;}
    return std::make_unique<Native>(s);
}
#else
std::unique_ptr<Game> nativeGame(discovery::Sampler&,std::string* why){if(why)*why="the terminal's delivery chain needs Windows";return nullptr;}
#endif
// ---- the lab's job -------------------------------------------------------------------------------------------------------
bool Lab::start(discovery::Sampler& s,uint64_t order,uint64_t now,std::string* why,Job::Rows rows){
    if(active()){if(why)*why="a delivery is running";return false;}
    std::string reason;auto g=nativeGame(s,&reason);
    if(!g){if(why)*why=reason;return false;}
    game_=std::move(g);job_=std::make_unique<Job>();job_->start(order,now,std::move(rows));return true;
}
void Lab::tick(const std::function<void(const std::string&)>& say,uint64_t now){
    if(!game_||!job_)return;
    const bool was=active();
    if(was)job_->step(*game_,now);
    for(auto& line:job_->takeLog())say(line);
    if(was&&!active())say(std::string("DELIVERY ")+(job_->state()==State::Done?"done":std::string("failed: ")+whyText(job_->why())));
}
std::string Lab::status() const {
    if(!job_)return "no delivery";
    static const char* names[]={"idle","waiting","completing","settling","done","failed"};
    return std::string(names[unsigned(job_->state())])+" order "+hex(job_->order())+(job_->state()==State::Failed?std::string(": ")+whyText(job_->why()):std::string());
}
Lab& lab(){static Lab l;return l;}
}
