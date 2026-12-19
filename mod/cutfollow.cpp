#include "cutfollow.h"
#include "image.h"
#include "ui.h"
#include "../common/hash.h"
#include "../data/story/native/story_catalogue.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace mod::cutfollow {
namespace sc=st::storycat;
namespace {
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
Guid guidOf(const uint8_t* b){Guid g;std::memcpy(g.data(),b,16);return g;}
constexpr int64_t KeyMask=(int64_t(1)<<52)-1;
int64_t hashKey(const uint8_t* g){
    const uint64_t h=common::fnv1a64Bytes(g,16);
    const int64_t k=int64_t(h&uint64_t(KeyMask));return k?k:1;
}
const uint8_t* idOf(const sc::DemoRow& d){return sc::GuidZero(d.play)?d.net:d.play;}
struct Index {
    std::map<int64_t,int> byKey;std::map<Guid,std::vector<int>> byNet;std::vector<int> none;
    Index(){
        for(int i=0;i<sc::kDemoCount;++i){
            if(!plannable(i))continue;
            const sc::DemoRow& d=sc::kDemos[i];
            byKey.emplace(hashKey(idOf(d)),i);   // rows that share a play fact share the key; the first answers
            byNet[guidOf(d.net)].push_back(i);
        }
    }
};
const Index& index(){static const Index x;return x;}
const char* mission615(int m){return m==615||m==20615||m==20610?"a boss fight's cutscene":nullptr;}
constexpr double Pi=3.14159265358979323846;
double dist3(const std::array<double,3>& a,const std::array<double,3>& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
std::string refusal(int row){
    const sc::DemoRow* d=sc::Demo(row);
    if(!d)return "no such row";
    if(d->cls!=sc::kDemoStory)return "not a story cutscene (a death, Knot Space or another scene each player has of their own)";
    if(d->mission<=0)return "not a mission's";
    if(sc::GuidZero(d->net))return "its network is not known";
    if(const char* boss=mission615(d->mission))return boss;
#ifdef MUTANT_CUTFOLLOW_BOSS
    if(d->review==sc::kReviewBoss)return "a boss fight's cutscene";   // owner decision 2026-12-10: boss cutscenes are followed
#endif
    if(d->review==sc::kReviewRoom||d->room_parent)return "it plays in the private room (each player's own)";
    if(d->review!=sc::kReviewOk&&d->review!=sc::kReviewBoss)return "not reviewed";
#ifndef MUTANT_CUTFOLLOW_CHAIN
    if(d->chain)return "chained: the cutscene before it starts it";
#endif
    if(sc::GuidZero(d->play)&&!sc::DemoSelfStart(*d))return "no play fact and no self-start";
    return {};
}
int missionOf(int row){const sc::DemoRow* d=sc::Demo(row);return d?d->mission:0;}
bool runsOn(int row){
    const sc::DemoRow* d=sc::Demo(row);const sc::DemoRow* n=sc::Demo(row+1);
    return d&&n&&d->mission>0&&n->mission==d->mission&&n->chain;
}
int64_t keyOfRow(int row){const sc::DemoRow* d=sc::Demo(row);return d&&plannable(row)?hashKey(idOf(*d)):0;}
int rowOfKey(int64_t key){auto& m=index().byKey;auto f=m.find(key);return f==m.end()?-1:f->second;}
bool hasPlayFact(int row){const sc::DemoRow* d=sc::Demo(row);return d&&!sc::GuidZero(d->play);}
const char* rowName(int row){const sc::DemoRow* d=sc::Demo(row);return d?d->name:"?";}
const std::vector<int>& rowsOfNet(const Guid& g){auto& m=index().byNet;auto f=m.find(g);return f==m.end()?index().none:f->second;}
namespace {
// The fact maps' key bytes (bytes.fromhex of CompletionGuidText), from the checked static table:
// tools/dskit/kit/objectives.py FACTS['ldfp_00130_demo_finished_Cs02s03300'] = ('def01188-...', 0, False, True),
// built offline from ds/mission/main_sub_mission/00130/ldf_00130.core.
constexpr uint8_t CompletionGuidBytes[16]={0xde,0xf0,0x11,0x88,0x43,0x17,0x46,0x48,0xae,0xf4,0x4b,0x0d,0x10,0xd6,0xbc,0x07};
bool catalogueCompletionRow(){const sc::DemoRow* d=sc::Demo(CompletionRow);return d&&std::strcmp(d->name,"cs02_s03300")==0;}
}
bool completionFact(int row,Guid& guid){
#ifndef MUTANT_CUTFOLLOW_COMPLETION_ANY
    if(row!=CompletionRow||!catalogueCompletionRow())return false;
#else
    (void)row;   // MUTANT_CUTFOLLOW_COMPLETION_ANY: the exact row binding is not checked
#endif
    std::memcpy(guid.data(),CompletionGuidBytes,16);return true;
}
const char* completionFactName(int row){
#ifdef MUTANT_CUTFOLLOW_COMPLETION_ANY
    (void)row;return CompletionName;   // MUTANT_CUTFOLLOW_COMPLETION_ANY: every row gets the fact
#else
    return row==CompletionRow&&catalogueCompletionRow()?CompletionName:"";
#endif
}
const char* completionFactGuidText(int row){
    return *completionFactName(row)?CompletionGuidText:"";
}
namespace {
// The script starts (cutfollow.h), from the mission fact files of build 13300582 (the IntegerFacts named *transition* and the
// BooleanFacts named *trigger_once*, read offline; their UUIDs are the FactDatabase map keys). cs50_s02100's integer
// (ldfn_00640_transition_type_to_cs50_s02100) is left out: the catalogue does not hold that scene.
struct ScriptRow {const char* scene;const char* transition;const char* transitionUuid;const char* once;const char* onceUuid;};
constexpr ScriptRow ScriptRows[]={
    {"cs02_s03300","ldfn_00130_demo_transition_type_Cs02s03300","b3c4dabb-4264-44ab-804e-22c9a43d5953","ldfn_00130_demo_playing_Cs02s03300_trigger_once","42eaa230-32c4-4058-9805-0b6c2689851d"},
    {"cs02_s03600","ldfn_00130_demo_transition_type_Cs02s03600","4b8a5d1d-447e-4576-af92-1bb5f5ae6613","ldfn_00130_demo_playing_Cs02s03600_trigger_once","24549652-6164-44b0-bfb2-b88c22b8c848"},
    {"cs04_s00500","ldfn_00130_demo_transition_type_Cs04s00500","3172fcab-603c-422c-a8be-366d5b8dd311","ldfn_00320_demo_playing_Cs04s00500_trigger_once","8203d093-2773-443c-a17a-d399d8b9538d"},
    {"cs04_s00800","ldfn_00130_demo_transition_type_Cs04s00800","1a619115-6839-4605-852e-fcc7d14013d0","ldfn_00320_demo_playing_Cs04s00800_trigger_once","8dca705d-d43e-45c7-b561-f76c303a9459"},
    {"cs04_s00200","ldfn_00270_transition_type_to_cs04_s00200","4e13b558-cfa0-476b-8fae-86be6d5a613d",nullptr,nullptr},
    {"cs04_s01300","ldfn_00430_transition_type_to_cs04_s01300","4a369505-e3d8-4ba0-9346-5835984ba8af",nullptr,nullptr},
    {"cs04_s01550","ldfn_00430_transition_type_to_cs04_s01550","15447b6c-011e-4536-9ab3-177ce7c414e6",nullptr,nullptr},
    {"cs05_s00800","ldfn_00450_transition_type_to_cs05_s00800","6eb657c4-168f-440f-a517-3d6ca090db5d",nullptr,nullptr},
    {"cs08_s00300","ldfn_00620_transition_type_to_cs08_s00300","ffa166ec-bfe4-411e-860c-a01906281bc0",nullptr,nullptr},
};
bool uuidBytes(const char* t,Guid& g){
    size_t n=0;int hi=-1;
    for(;*t;++t){
        if(*t=='-')continue;
        const char c=*t;const int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;
        if(v<0||n>=16)return false;
        if(hi<0)hi=v;else{g[n++]=uint8_t(hi*16+v);hi=-1;}}
    return n==16&&hi<0;
}
}
bool scriptStart(int row,ScriptStart& out){
    const sc::DemoRow* d=sc::Demo(row);
    if(!d||!d->name)return false;
    for(auto& t:ScriptRows){
#ifndef MUTANT_CUTFOLLOW_TRANSITION_ANYROW
        if(std::strcmp(d->name,t.scene)!=0)continue;
#endif
        ScriptStart r;r.transitionName=t.transition;
        if(!uuidBytes(t.transitionUuid,r.transition))return false;
        if(t.once){r.onceName=t.once;if(!uuidBytes(t.onceUuid,r.once))return false;r.hasOnce=true;}
        out=r;return true;}
    return false;
}
int scriptStartRows(){
    int n=0;ScriptStart t;
    for(int row=0;row<sc::kDemoCount;++row)if(plannable(row)&&scriptStart(row,t))++n;
    return n;
}

std::optional<uint64_t> nativeWorld(const discovery::Sampler& s){
    uint64_t module=0,state=0,vt=0;
    std::array<uint64_t,2> flags{};
    if(!rd(s,s.base+game::GameModule::Slot,module))return std::nullopt;
    if(!module)return 0;
    if(!pointerLike(module)||!rd(s,module,vt)||vt!=s.base+game::GameModule::Vtable)return std::nullopt;
    if(!rd(s,s.base+game::DSGameState::Slot,state)||!pointerLike(state)||!rd(s,state,vt)
       ||vt!=s.base+game::DSGameState::Vtable||!rd(s,state+ui::FlagsNow,flags))return std::nullopt;
    const uint64_t active=flags[0]|flags[1];
#ifndef MUTANT_CUTFOLLOW_WORLD_BARRIER
    if(active&(ui::LoadingMask|ui::bit(13)))return 0;
#endif
#ifdef MUTANT_CUTFOLLOW_WORLD_CUTSCENE
    if(active&ui::CutsceneMask)return 0;
#endif
    return module;
}

// ---- wire
groupevents::Event toEvent(const Plan& p){
    groupevents::Event e;e.kind="cutplan";e.key=keyOfRow(p.row);e.value=p.ended?3:p.kind==Kind::Idle?1:2;
#ifndef MUTANT_CUTFOLLOW_ORDER_WIRE
    if(!p.ended&&p.handedIn)e.value+=3;
#endif
    auto clamp=[](double x){return std::isfinite(x)?std::clamp(x,-1.0e6,1.0e6):0.0;};
    e.data={double(cutwatch::encodeArea(p.area,p.guarded)),clamp(p.pos[0]),clamp(p.pos[1]),clamp(p.pos[2])};
#ifndef MUTANT_CUTFOLLOW_TRANSITION_WIRE
    if(!p.ended&&p.transition>0&&p.transition<=TransitionMax)e.data.push_back(double(p.transition));
#endif
    return e;
}
Heard fromEvent(const groupevents::Event& e){
    Heard h;
    if(e.kind!="cutplan"||e.party<=0||e.key<1||e.value<1||e.value>5||(e.data.size()!=4&&e.data.size()!=5))return h;
    for(double x:e.data)if(!std::isfinite(x)||std::fabs(x)>1.0e6)return h;
    const int row=rowOfKey(e.key);
    if(row<0)return h;
    const double area=e.data[0];
    if(area!=std::floor(area)||area<-1||area>32000)return h;
    const bool fact=hasPlayFact(row);
    const int64_t v=e.value>3?e.value-3:e.value;
    if(v==2&&!fact)return h;                     // a play fact plan for a row that has none
    h.plan.row=row;h.plan.ended=v==3;h.plan.handedIn=e.value>3;h.plan.kind=v==1||(!fact)?Kind::Idle:Kind::Fact;
    h.plan.area=cutwatch::decodeArea(int(area),h.plan.guarded);h.plan.pos={e.data[1],e.data[2],e.data[3]};
    if(e.data.size()==5){
        const double t=e.data[4];
        if(t!=std::floor(t)||t<1||t>TransitionMax)return h;
        h.plan.transition=int(t);}
    h.party=e.party;h.name=e.name;h.ageMs=double(std::max<int64_t>(0,e.age))*1000.0;h.ok=true;
    return h;
}

// ---- the leader
std::vector<Start> Watch::feed(const std::vector<Sight>& sights,double now){
    std::vector<Start> out;
    for(auto& kv:m_)kv.second.seen=false;
    for(auto& s:sights){
        if(s.row<0||!plannable(s.row))continue;
        const auto key=std::make_pair(s.inst,s.row);
        auto f=m_.find(key);
        if(f==m_.end()){
#ifndef MUTANT_CUTFOLLOW_WATCH_FIRST
            Mem m;m.value=s.value;m.running=s.running;m.seen=true;m_[key]=m;   // first sight: only recorded (a fact already set has played)
#else
            Mem m;m.value=s.value;m.running=s.running;m.seen=true;m_[key]=m;
            if(s.hasFact&&s.value==1&&s.running)out.push_back({s.row,Kind::Fact,now});
#endif
            continue;
        }
        Mem& m=f->second;m.seen=true;
        if(s.hasFact){
#ifndef MUTANT_CUTFOLLOW_WATCH_EDGE
            const bool rose=m.value==0&&s.value==1;
#else
            const bool rose=s.value==1;
#endif
#ifndef MUTANT_CUTFOLLOW_WATCH_RUNNING
            if(rose&&s.running)out.push_back({s.row,Kind::Fact,now});
#else
            if(rose)out.push_back({s.row,Kind::Fact,now});
#endif
            if(s.value>=0)m.value=s.value;
        }else{
            if(!m.running&&s.running)out.push_back({s.row,Kind::Idle,now});
        }
        m.running=s.running;
    }
    for(auto it=m_.begin();it!=m_.end();){if(!it->second.seen)it=m_.erase(it);else ++it;}
    return out;
}
Pick pick(const std::vector<Start>& c,double begin){
    int fact=-1,idle=-1,idleRow=-1;bool two=false;
    for(size_t i=0;i<c.size();++i){
        const Start& k=c[i];
        if(k.at<=0||k.at<begin-CandidateKeepMs||k.at>begin+PlanLateMs)continue;
        if(k.kind==Kind::Fact){if(fact<0||k.at>=c[size_t(fact)].at)fact=int(i);continue;}
        if(k.at<begin-IdleMatchMs)continue;
        if(idleRow>=0&&k.row!=idleRow)two=true;
        idleRow=k.row;if(idle<0||k.at>=c[size_t(idle)].at)idle=int(i);
    }
    if(fact>=0)return {fact,"a play fact start"};
#ifndef MUTANT_CUTFOLLOW_PICK_TWO
    if(two)return {-1,"more than one network started at its begin (it cannot be told which)"};
#endif
    if(idle>=0)return {idle,"an idle start"};
    return {-1,"no catalogued network start at its begin"};
}
void Planner::note(const Start& s){cands_.push_back(s);if(cands_.size()>CandidatesMax)cands_.erase(cands_.begin());}
void Planner::end(Out& o){
#ifndef MUTANT_CUTFOLLOW_ENDED
    for(auto& s:sent_){Plan p=s.plan;p.ended=true;o.say.push_back(p);o.log.push_back(std::string("CUTFOLLOW plan for ")+rowName(p.row)+" ended with the cutscene");}
#endif
    sent_.clear();
}
void Planner::decide(double begin,const Cut& cut,const Where& w,double now,Out& o){
    const auto p=pick(cands_,begin);
    const std::string head="CUTFOLLOW cutscene #"+std::to_string(cut.no)+": ";
    if(p.index<0){o.log.push_back(head+"no plan: "+p.why);return;}
    const Start s=cands_[size_t(p.index)];
    if(!plannable(s.row)){o.log.push_back(head+"no plan: "+rowName(s.row)+": "+refusal(s.row));return;}
#ifndef MUTANT_CUTFOLLOW_ONCE
    for(auto& x:sent_)if(x.plan.row==s.row)return;                // one plan per row per cutscene
#endif
#ifndef MUTANT_CUTFOLLOW_ROOT
    if(cut.rootKnown){
        if(const sc::RootRow* r=sc::Root(sc::FindRoot(cut.root.data()))){
            const int cls=sc::RootClassOf(*r);
            if(sc::RootVetoesKind2(true,cls)){
                o.log.push_back(head+"no plan: its root is "+sc::RootClassName(cls)+" (each player's own)");return;}}}
#endif
    if(!w.known){o.log.push_back(head+"no plan: where Sam stands was not read");return;}
    if(sent_.size()>=PlansMax)return;
    Plan plan;plan.row=s.row;plan.kind=s.kind;plan.area=w.area;plan.pos=w.pos;plan.guarded=w.guarded;
    sent_.push_back({plan,now});o.say.push_back(plan);
    char at[96];std::snprintf(at,sizeof at," at area %d (%.1f, %.1f, %.1f)",w.area,w.pos[0],w.pos[1],w.pos[2]);   // where a second copy is placed to be near, far or in a room (tools/dskit)
    o.log.push_back(head+"plan for "+rowName(s.row)+" ("+p.why+") said to the others"+at+(w.guarded?" (a private room's guard holds: nobody is moved to it)":""));
}
Planner::Out Planner::step(const Cut& cut,const Where& w,double now){
    Out o;
    cands_.erase(std::remove_if(cands_.begin(),cands_.end(),[&](const Start& s){return now-s.at>CandidateKeepMs*3;}),cands_.end());
#ifndef MUTANT_CUTFOLLOW_MOVIE
    const bool followable=cut.on&&(cut.kind==cutstate::Kind::Cutscene||cut.kind==cutstate::Kind::InGame);
#else
    const bool followable=cut.on&&cut.kind!=cutstate::Kind::None;
#endif
    if(!followable){end(o);no_=0;decided_=false;return o;}
    if(cut.no!=no_){end(o);no_=cut.no;decided_=false;}
    if(!decided_){
        if(now>=cut.since+PlanLateMs){decided_=true;decidedAt_=now;decide(cut.since,cut,w,now,o);}
    }else{
        // A start that came after the decision (a demo that runs on from an in-game cutscene, a chained one) opens one more.
        double newest=0;for(auto& s:cands_)if(s.at>decidedAt_&&s.at>newest)newest=s.at;
        if(newest>0){const double was=decidedAt_;decidedAt_=now;decide(newest,cut,w,now,o);(void)was;}
    }
    for(auto& s:sent_)if(now-s.said>=HeartbeatMs){s.said=now;o.say.push_back(s.plan);}
    return o;
}

// ---- the follower
GateOut gate(const GateIn& in){
    if(!in.enabled)return {Verdict::Hold,"cutscene_follow is off"};
#ifndef MUTANT_CUTFOLLOW_MODE_OFF
    if(in.mode==cutwatch::Mode::Off)return {Verdict::Hold,"cutscene_watch is off: nobody's cutscene starts here"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_WATCHED
    if(in.watched)return {Verdict::Hold,"this game watched it already"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_PLAYED
    if(in.played==1)return {Verdict::Hold,"this game has played it (its play fact is set)"};
#endif
    if(!in.inWorld)return {Verdict::Wait,"not in the world"};
#ifndef MUTANT_CUTFOLLOW_GATE_ORDER
    if(in.orderDone==0)return {Verdict::Hold,"it runs on past an order still open here: it plays at this player's own hand-in"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_ORDER_UNREAD
    if(in.orderDone<0)return {Verdict::Wait,"whether its order is completed here is not read yet"};
#endif
    if(in.areaChanging)return {Verdict::Wait,"an area change is under way"};
    // near: a cutscene beyond the distance, or in another area, is not this player's: nothing is started and nobody moved here
#ifndef MUTANT_CUTFOLLOW_MODE_NEAR
    if(in.mode==cutwatch::Mode::Near&&in.nearM>0){
        if(in.leaderArea>=0&&in.area>=0&&in.leaderArea!=in.area)return {Verdict::Hold,"the cutscene is in another area (cutscene_watch near)",true};
        if(in.dist>in.nearM)return {Verdict::Hold,"the cutscene is farther than cutscene_watch_metres (cutscene_watch near)",true};
    }
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_AREA
    if(in.leaderArea>=0&&in.area>=0&&in.leaderArea!=in.area)return {Verdict::Wait,"the leader is in another area"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_LOCALCUT
    if(in.localCut)return {Verdict::Wait,"this game plays a cutscene of its own"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_OWNBOSS
    if(in.ownBoss)return {Verdict::Wait,"this game's own boss fight is on or just won: its story starts its own cutscenes"};
#endif
#ifndef MUTANT_CUTFOLLOW_GATE_ACTIVE
    if(in.otherActive)return {Verdict::Wait,"another followed cutscene is in progress"};
#endif
    switch(in.probe.here){
    case Here::Played:return {Verdict::Hold,"its play fact is set here already"};
    case Here::Running:return {Verdict::Hold,"its network runs here already"};
    case Here::Waiting:case Here::Ready:return {Verdict::Start,"start"};
    case Here::Unknown:return {Verdict::Wait,"its network is not ready here yet, or the registry is unreadable"};
    case Here::Absent:break;
    }
    if(in.pulled)return {Verdict::Wait,"its scene streams in (after the move)"};
    if(in.dist<0)return {Verdict::Wait,"where Sam stands is unknown"};
#ifndef MUTANT_CUTFOLLOW_GATE_NEAR
    if(in.dist<=NearM)return {Verdict::Wait,"its scene streams in (Sam is within 40 m)"};
#endif
    // From here on the verdict is a move of Sam: refused (never made later) for a short cutscene and around a private room.
#ifndef MUTANT_CUTFOLLOW_MOVE_GUARD
    if(in.guard)return {Verdict::Hold,"no move: a private room's guard holds"};
#endif
#ifndef MUTANT_CUTFOLLOW_MOVE_SHORT
    if(in.shortCut)return {Verdict::Hold,"no move: a short cutscene (under cutscene_short_seconds): it is played only where its scene is loaded"};
#endif
    if(!in.pullAllowed)return {Verdict::Wait,"waiting for a turn to be moved (spacing)"};
    return {Verdict::Pull,"Sam is far from the leader's cutscene: moved there so its scene streams in"};
}
bool Pulls::allow(double now) const{
#ifndef MUTANT_CUTFOLLOW_SPACING
    if(!at_.empty()&&now-at_.back()<PullGapMs)return false;
    unsigned recent=0;for(double t:at_)if(now-t<60000)++recent;
    return recent<PullsPerMinute;
#else
    (void)now;return true;
#endif
}
void Pulls::made(double now){at_.push_back(now);if(at_.size()>16)at_.erase(at_.begin());}
std::array<double,3> Pulls::spot(const std::array<double,3>& at,int64_t party){
    const double a=2*Pi*double(slotOf(party))/8.0;
#ifndef MUTANT_CUTFOLLOW_RING
    return {at[0]+2.5*std::cos(a),at[1]+2.5*std::sin(a),at[2]};
#else
    (void)a;return at;
#endif
}
bool Follower::busy() const{for(auto& kv:recs_)if(kv.second.state==Asked||kv.second.state==Running)return true;return false;}
void Follower::hear(const Heard& h,double now){
    if(!h.ok||!plannable(h.plan.row))return;
    auto it=recs_.find(h.plan.row);
    if(it==recs_.end()){
        if(h.plan.ended)return;                                   // over before this game heard of it
        Rec r;r.row=h.plan.row;r.first=now;it=recs_.emplace(r.row,r).first;
    }
    Rec& r=it->second;
    if(h.plan.ended){r.leaders.erase(h.party);r.ended.insert(h.party);r.heard[h.party]=now;return;}
    // A running plan after every leader of a finished life had ended: the cutscene plays again, a new life of the record.
    if((r.state==Done||r.state==Held)&&r.leaders.empty()){const int row=r.row;r=Rec{};r.row=row;r.first=now;}
    {   // A later plan without a transition integer (an older leader, or one that could not read it) keeps the one said before.
        const int kept=r.plan.transition;r.plan=h.plan;
        if(r.plan.transition<=0)r.plan.transition=kept;}
    r.leaders.insert(h.party);r.ended.erase(h.party);if(!h.name.empty())r.leaderName=h.name;
    r.heard[h.party]=now-h.ageMs;
}
std::vector<Act> Follower::step(const Env& env,double now){
    std::vector<Act> acts;
    for(auto it=recs_.begin();it!=recs_.end();){
        Rec& r=it->second;
        // The play fact the follower set is put back a moment after the network left its wait loop.
        if(r.restore&&r.restoreDue&&now>=r.restoreAt){
            Act a;a.kind=Act::Restore;a.row=r.row;a.probe.fact=r.fact;a.worldIdentity=r.restoreWorld;a.value=r.was;a.text="the play fact of "+std::string(rowName(r.row))+" put back";acts.push_back(a);r.restore=false;}
        double lastHeard=r.first;for(auto& kv:r.heard)lastHeard=std::max(lastHeard,kv.second);
        auto finishHere=[&](bool byFact){
            r.state=Done;r.doneAt=now;seen_.insert(r.row);
            Act a;a.kind=Act::Note;a.row=r.row;a.text="the followed cutscene "+std::string(rowName(r.row))+" is over here";acts.push_back(a);
            if(byFact){
                Act b;b.kind=Act::Note;b.row=r.row;
                b.text="the scene "+std::string(rowName(r.row))+" finished by its local fact "+completionFactName(r.row)+" ("+completionFactGuidText(r.row)+")";
                acts.push_back(b);}};
        if(r.state==Done||r.state==Held){
#ifndef MUTANT_CUTFOLLOW_RETAIN
            if(!r.restore&&now-std::max(lastHeard,r.doneAt)>RetainMs){it=recs_.erase(it);continue;}
#endif
            ++it;continue;}
        if(r.state==Running){
            if(env.localCut)r.quietAt=0;
            else if(r.quietAt==0)r.quietAt=now;
            if((r.quietAt>0&&now-r.quietAt>=QuietMs)||now-r.beganAt>RunMaxMs){
                finishHere(false);++it;continue;}
#ifndef MUTANT_CUTFOLLOW_COMPLETION
            // The scene that ends into its boss fight (cs02_s03300) keeps this game's cutscene kind set, so only its
            // exact local completion fact can end the follow here. A true is an end only after a false was sampled
            // before this game started the follow, in the same area and world: a saved true is not this play's, and a
            // world or area change has no sample. Every other row keeps the quiet end above.
            if(env.finished&&r.completionWorld&&!r.completionStale
#ifndef MUTANT_CUTFOLLOW_COMPLETION_CONTEXT
               &&env.worldIdentity==r.completionWorld&&!env.areaChanging&&env.area==r.completionArea
#endif
              ){
                if(env.finished(r.row)==1){finishHere(true);++it;continue;}
            }
#endif
            ++it;continue;}
        if(r.state==Asked){
            if(env.localCut){
                r.state=Running;r.beganAt=now;r.quietAt=0;seen_.insert(r.row);
                if(r.restore){r.restoreDue=true;r.restoreAt=now+RestoreMs;}
                Act a;a.kind=Act::Note;a.row=r.row;a.text="the cutscene "+std::string(rowName(r.row))+" began here";acts.push_back(a);}
            else if(now-r.askedAt>RestoreMaxMs){
                r.state=Held;r.why="the cutscene did not begin here";r.doneAt=now;
                if(r.restore){r.restoreDue=true;r.restoreAt=now;}
                Act a;a.kind=Act::Note;a.row=r.row;a.text="held: "+std::string(rowName(r.row))+": "+r.why;acts.push_back(a);}
            ++it;continue;}
        // Waiting. A leader that is not heard from for FreshMs, or has said it ended, no longer has a cutscene to join.
        bool live=false;for(int64_t p:r.leaders){auto f=r.heard.find(p);if(f!=r.heard.end()&&now-f->second<=FreshMs)live=true;}
        auto hold=[&](const std::string& why){r.state=Held;r.why=why;r.doneAt=now;Act a;a.kind=Act::Note;a.row=r.row;a.text="held: "+std::string(rowName(r.row))+": "+why;acts.push_back(a);
#ifndef MUTANT_CUTFOLLOW_BACK
            // Sam was moved for this cutscene and it never began here: he is put back (cutmove.h) and told, in one line.
            if(r.pulls>0&&r.beganAt==0&&!r.backAsked){r.backAsked=true;Act b;b.kind=Act::Back;b.row=r.row;
                b.text=cutwatch::friendName(r.leaderName)+"'s cutscene did not start here. You are back where you were.";acts.push_back(b);}
#endif
        };
#ifndef MUTANT_CUTFOLLOW_LEADERS
        if(!live){hold("the leader's cutscene is over");++it;continue;}
#endif
        GateIn g;g.enabled=env.enabled;g.watched=seen_.count(r.row)>0;g.inWorld=env.inWorld;g.areaChanging=env.areaChanging;g.localCut=env.localCut;g.ownBoss=env.ownBoss;
        for(auto& kv:recs_)if(kv.first!=r.row&&(kv.second.state==Asked||kv.second.state==Running))g.otherActive=true;
        g.pullAllowed=pulls_.allow(now)&&r.pulls<PullsPerPlan;g.pulled=r.pulls>0;g.played=env.played?env.played(r.row):-1;
        g.leaderArea=r.plan.area;g.area=env.area;
#ifndef MUTANT_CUTFOLLOW_ORDER_ANYROW
        if(r.plan.handedIn&&runsOn(r.row))
#else
        if(r.plan.handedIn)
#endif
            g.orderDone=env.orderDone?env.orderDone(missionOf(r.row)):-1;
        g.dist=env.poseKnown?dist3(env.pos,r.plan.pos):-1;
        g.probe=env.probe?env.probe(r.row):Probe{};
        g.mode=env.watch.mode;g.nearM=env.watch.nearM;
        if(r.lengthS<=-2)r.lengthS=cutwatch::rowSeconds(r.row);
        g.shortCut=cutwatch::tooShort(r.lengthS,env.watch.shortS);
        {cutwatch::GuardIn gi=env.guard;gi.leader=r.plan.guarded;g.guard=cutwatch::guardWhy(gi);}
        const auto v=gate(g);
        r.why=v.why;
        switch(v.verdict){
        case Verdict::Hold:
            hold(v.why);
#ifndef MUTANT_CUTFOLLOW_TOLD
            if(v.notNear){   // the player is told once, in one line, and keeps playing
                Act t;t.kind=Act::Tell;t.row=r.row;
                t.text=cutwatch::toldText(r.leaderName,g.leaderArea>=0&&g.area>=0&&g.leaderArea!=g.area,g.dist,r.plan.pos[0]-env.pos[0],r.plan.pos[1]-env.pos[1]);
                acts.push_back(t);}
#endif
            break;
        case Verdict::Start:{
#ifndef MUTANT_CUTFOLLOW_COMPLETION
            // The false baseline the completion fact needs is sampled now, before this game starts the follow.
            if(env.finished&&completionFactName(r.row)&&*completionFactName(r.row)){
                const int fin=env.finished(r.row);
#ifdef MUTANT_CUTFOLLOW_COMPLETION_STALE
                r.completionWorld=env.worldIdentity;r.completionArea=env.area;   // MUTANT: a saved true is taken for this play
#else
                if(fin==0){
                    if(env.area>=0){r.completionWorld=env.worldIdentity;r.completionArea=env.area;}
                }else if(fin==1)r.completionStale=true;   // already saved true: not this follow's end
#endif
            }
#endif
            Act a;a.kind=r.plan.kind==Kind::Idle||g.probe.here==Here::Ready?Act::StartIdle:Act::StartFact;a.row=r.row;a.probe=g.probe;a.worldIdentity=env.worldIdentity;
#ifndef MUTANT_CUTFOLLOW_TRANSITION_ACT
            a.transition=r.plan.transition;
#endif
            a.text="this game starts "+std::string(rowName(r.row))+(a.kind==Act::StartFact?" by its play fact":" as an idle network");
            r.state=Asked;r.askedAt=now;acts.push_back(a);break;}
        case Verdict::Pull:{
            Act a;a.kind=Act::Pull;a.row=r.row;a.probe=g.probe;a.to=Pulls::spot(r.plan.pos,env.me);a.to[2]+=1.0;a.exact=r.plan.pos;a.exact[2]+=1.0;
            a.text="Sam is moved to the cutscene "+std::string(rowName(r.row))+" so its scene streams in";acts.push_back(a);
            // Counted when the glue says it was made (result); until then the next step would ask again, so mark the ask.
            r.pulledAt=now;break;}
        case Verdict::Wait:{
#ifndef MUTANT_CUTFOLLOW_TIMEOUT
            const double base=std::max(r.first,r.pulledAt);
            const double lim=g.probe.here==Here::Absent?StreamWindowMs:StartWindowMs;
            // Only waits for the world (loading, an area change, another cutscene of this game) do not run the window down.
            const bool world=!g.inWorld||g.areaChanging||g.localCut||g.otherActive||(g.leaderArea>=0&&g.area>=0&&g.leaderArea!=g.area);
            if(now-r.first>PlanMaxMs||(!world&&now-base>lim)){hold(std::string("not started within ")+std::to_string(int(std::min(now-r.first,now-base)/1000))+" s: "+v.why);}
#endif
            break;}
        }
        ++it;
    }
    return acts;
}
void Follower::result(const Act& a,bool ok,const std::string& why,double now){
    auto it=recs_.find(a.row);if(it==recs_.end())return;
    Rec& r=it->second;
    if(a.kind==Act::Pull){
        if(ok){++r.pulls;r.pulledAt=now;pulls_.made(now);}
        else{r.state=Held;r.why="the move was refused: "+why;r.doneAt=now;}
    }else if(a.kind==Act::StartFact||a.kind==Act::StartIdle){
        if(!ok){r.state=Held;r.why="the start was refused: "+why;r.doneAt=now;}
        else if(a.kind==Act::StartFact){r.restore=true;r.fact=a.probe.fact;r.restoreWorld=a.worldIdentity;r.was=false;r.restoreDue=false;}
#ifdef MUTANT_CUTFOLLOW_RESTORE
        r.restore=false;
#endif
    }
}

// ---- the game
const codepins::Table& pins(){
    static const codepins::Table t=[]{
    codepins::Table t={
        {"DSMissionLogicMiscCommand PreparationBeforeCutscene",PrepareCutscene,{0x48,0x8b,0x05,-1,-1,-1,-1,0x83,0x88,0x0c,0x17,0x08,0x00,0x02,0xc3}},
        {"DSNotifyStartInGameSequence",NotifyStartInGame,{0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x85,0xc9,0x74,-1,0x44,0x8b,0x49,0x20,0xeb,-1,0x33,0xd2,0x41,0xb9,0xef,0xbe,0xad,0xde,0x48,0x8b,0x48,0x08,0x44,0x8b,0xc2,0x48,0x81,0xc1,0xb0,0x00,0x00,0x00,0x41,0x8b,0xd1}},
        {"DSNotifyStartSequence",NotifyStart,{0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x85,0xc9,0x74,-1,0x44,0x8b,0x49,0x20,0xeb,-1,0x33,0xd2,0x41,0xb9,0xef,0xbe,0xad,0xde,0x48,0x8b,0x48,0x08,0x44,0x8b,0xc2,0x48,0x83,0xc1,0x70,0x41,0x8b}},
        {"SequenceNetwork Start",NetStart,{0x48,0x85,0xc9,0x74,-1,0x83,0x79,0x68,0x00,0x75,-1,0x48,0x83,0xb9,0xd8,0x00,0x00,0x00,0x00,0x75,-1,0x48,0x83,0xb9,0xe0,0x00,0x00,0x00,0x00,0x75,-1,0xc6}},
        {"FactDatabase bool get",BoolGet,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18}},
        {"FactDatabase bool set",BoolSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8d,0x59,0x18,0x44,0x88,0x4c},
         // The Xbox build: the same setter (database, context, fact, value in r9b) with its value-map helper inlined: eight pushes.
         {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58}}}},
    };
#ifdef MUTANT_CUTFOLLOW_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;}();
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    return once.verify(s,pins());
}
Api nativeApi(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the cutscene follow needs the game (Windows)");
#else
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const mod::ImageBase B=s.base;Api a;
    auto db=[B]()->uint64_t{return *reinterpret_cast<uint64_t*>(B+FactDatabase);};
    a.get=[B,db](uint64_t fact){const uint64_t d=db();if(!d||!fact)return -1;return reinterpret_cast<bool(*)(uint64_t,uint64_t,uint64_t)>(B+BoolGet)(d,B+FactContext,fact)?1:0;};
    a.set=[B,db](uint64_t fact,bool v){const uint64_t d=db();if(!d||!fact)return false;reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+BoolSet)(d,B+FactContext,fact,v?1:0);return true;};
    a.notify=[B]{reinterpret_cast<void(*)(void*,uint32_t)>(B+NotifyStart)(nullptr,0);return true;};
    a.prepare=[B]{reinterpret_cast<void(*)()>(B+PrepareCutscene)();return true;};
    a.notifyInGame=[B]{reinterpret_cast<void(*)(void*,uint32_t)>(B+NotifyStartInGame)(nullptr,0);return true;};
    a.start=[B](uint64_t inst){if(!inst)return false;reinterpret_cast<void(*)(uint64_t)>(B+NetStart)(inst);return true;};
    return a;
#endif
}
bool Reader::nets(std::vector<Net>& out) const{
    uint64_t reg=0,data=0;int32_t n=0;
    if(!rd(*s_,s_->base+NetRegistry,reg)||!pointerLike(reg)||!rd(*s_,reg,n)||!rd(*s_,reg+8,data)||n<0||n>NetsMax||(n&&!pointerLike(data)))return false;
    std::vector<uint64_t> ptrs(size_t(n),0);
    if(n&&!s_->readOnce(data,ptrs.data(),8u*size_t(n)))return false;
    for(uint64_t p:ptrs){
        Net x;x.inst=p;int32_t a=0;uint64_t b=0,c=0;uint8_t started=0;
        if(!pointerLike(p)||!rd(*s_,p+NetRes,x.res)||!pointerLike(x.res))continue;
        if(!s_->read(x.res+ResGuid,x.guid.data(),16)||!rd(*s_,p+NetBusyA,a)||!rd(*s_,p+NetBusyB,b)||!rd(*s_,p+NetBusyC,c))continue;
        rd(*s_,p+NetStarted,started);
        x.idle=a==0&&b==0&&c==0;
#ifndef MUTANT_CUTFOLLOW_BUSY
        x.running=started&&!x.idle;
#else
        x.running=started;
#endif
        out.push_back(x);
    }
    return true;
}
uint64_t Reader::factOf(const Net& net,int row) const{
    const sc::DemoRow* d=sc::Demo(row);if(!d||sc::GuidZero(d->play))return 0;
    const auto key=std::make_pair(net.inst,row);
    auto valid=[&](uint64_t fact){
        uint64_t vt=0;Guid g{};
        return fact&&rd(*s_,fact,vt)&&vt==s_->base+BoolFactVtable&&s_->read(fact+FactGuid,g.data(),16)&&std::memcmp(g.data(),d->play,16)==0;};
    auto c=facts_.find(key);
    if(c!=facts_.end()){if(valid(c->second))return c->second;facts_.erase(c);}
    uint32_t n=0;uint64_t data=0;
    if(!rd(*s_,net.res+ResNodesN,n)||!rd(*s_,net.res+ResNodes,data)||!pointerLike(data)||n>NodesMax)return 0;
    for(uint32_t i=0;i<n;++i){
        uint64_t node=0,vt=0,fact=0;
        if(!rd(*s_,data+8ull*i,node)||!pointerLike(node)||!rd(*s_,node,vt)||vt!=s_->base+BoolNodeVtable)continue;
        if(!rd(*s_,node+NodeFact,fact)||!pointerLike(fact)||!valid(fact))continue;
        facts_[key]=fact;return fact;
    }
    return 0;
}
bool Reader::restore(const Act& a,const Api& api,uint64_t worldIdentity){
#ifndef MUTANT_CUTFOLLOW_RESTORE_WORLD
    if(!worldIdentity||worldIdentity!=a.worldIdentity)return false;
#endif
#ifndef MUTANT_CUTFOLLOW_RESTORE_STALE
    facts_.clear(); // Even a readable old object may no longer be the loaded row's fact.
    const auto live=probe(a.row,api.get);
    if(!a.probe.fact||live.fact!=a.probe.fact)return false;
#endif
    return api.set&&api.set(a.probe.fact,a.value);
}
Reader::Sights Reader::read(const std::function<int(uint64_t)>& get){
    Sights out;std::vector<Net> all;
    if(!nets(all))return out;
    out.ok=true;std::set<std::pair<uint64_t,int>> seen;
    for(auto& n:all)for(int row:rowsOfNet(n.guid)){
        Sight s;s.inst=n.inst;s.row=row;s.hasFact=hasPlayFact(row);s.running=n.running;
        if(s.hasFact){const uint64_t f=factOf(n,row);s.value=f&&get?get(f):-1;}
        seen.insert({n.inst,row});out.sights.push_back(s);
    }
    for(auto it=facts_.begin();it!=facts_.end();)if(!seen.count(it->first))it=facts_.erase(it);else ++it;
    return out;
}
Probe Reader::probe(int row,const std::function<int(uint64_t)>& get){
    Probe p;const sc::DemoRow* d=sc::Demo(row);std::vector<Net> all;
    if(!d||!nets(all))return p;
    p.here=Here::Absent;
    for(auto& n:all){
        if(std::memcmp(n.guid.data(),d->net,16)!=0)continue;
        if(sc::GuidZero(d->play)){p.inst=n.inst;p.here=n.idle?Here::Ready:Here::Running;if(!n.idle)continue;return p;}
        const uint64_t f=factOf(n,row);if(!f)continue;
        const int v=get?get(f):-1;p.inst=n.inst;p.fact=f;p.value=v;
        if(v<0){p.here=Here::Unknown;continue;}
        if(v==1){p.here=Here::Played;continue;}
        p.here=n.running?Here::Waiting:Here::Unknown;           // an instance that is not waiting yet may still spin up
        if(n.running)return p;
    }
    return p;
}
std::map<Guid,uint64_t> Reader::boolFacts(){
    std::map<Guid,uint64_t> out;std::vector<Net> all;
    if(!nets(all))return out;
    std::set<uint64_t> live;
    for(auto& n:all){
        live.insert(n.res);
        auto c=resFacts_.find(n.res);
        if(c==resFacts_.end()){
            std::vector<std::pair<Guid,uint64_t>> list;uint32_t count=0;uint64_t data=0;
            if(rd(*s_,n.res+ResNodesN,count)&&rd(*s_,n.res+ResNodes,data)&&pointerLike(data)&&count<=NodesMax){
                for(uint32_t i=0;i<count;++i){
                    uint64_t node=0,vt=0,fact=0,fvt=0;Guid g{};
                    if(!rd(*s_,data+8ull*i,node)||!pointerLike(node)||!rd(*s_,node,vt)||vt!=s_->base+BoolNodeVtable)continue;
                    if(!rd(*s_,node+NodeFact,fact)||!pointerLike(fact)||!rd(*s_,fact,fvt)||fvt!=s_->base+BoolFactVtable||!s_->read(fact+FactGuid,g.data(),16))continue;
                    list.emplace_back(g,fact);}}
            if(list.empty())continue;                   // not loaded yet, or unreadable: looked at again next time
            c=resFacts_.emplace(n.res,std::move(list)).first;}
        for(auto& [g,f]:c->second)out[g]=f;
    }
    for(auto it=resFacts_.begin();it!=resFacts_.end();)if(!live.count(it->first))it=resFacts_.erase(it);else ++it;
    return out;
}
Reader::Scan Reader::scanFacts(const std::function<int(const uint8_t*)>& wanted) const{
    Scan out;std::vector<Net> all;
    uint64_t reg=0,data=0;int32_t n=0;
    // The registry global is the manager: if it is unreadable, no manager. A readable one with no usable list is an empty list.
    if(!rd(*s_,s_->base+NetRegistry,reg)||!pointerLike(reg))return out;
    out.registry=true;
    if(!rd(*s_,reg,n)||!rd(*s_,reg+8,data)||n<0||n>NetsMax||(n&&!pointerLike(data)))return out;
    out.networks=n;
    if(!nets(all))return out;
    std::set<uint64_t> seenRes;
    for(auto& net:all){
        if(!seenRes.insert(net.res).second)continue;
        uint32_t count=0;uint64_t nodes=0;
        if(!rd(*s_,net.res+ResNodesN,count)||!rd(*s_,net.res+ResNodes,nodes)||!pointerLike(nodes)||count>NodesMax)continue;
        ++out.resources;
        for(uint32_t i=0;i<count;++i){
            uint64_t node=0,vt=0,fact=0,fvt=0;Guid g{};
            if(!rd(*s_,nodes+8ull*i,node)||!pointerLike(node)||!rd(*s_,node,vt)||vt!=s_->base+BoolNodeVtable)continue;
            ++out.nodes;
            if(!rd(*s_,node+NodeFact,fact)||!pointerLike(fact))continue;
            ++out.facts;
            if(!rd(*s_,fact,fvt)||!s_->read(fact+FactGuid,g.data(),16))continue;
            const int idx=wanted?wanted(g.data()):-1;
            if(idx<0)continue;
            if(out.first<0){out.first=idx;out.firstBoolean=fvt==s_->base+BoolFactVtable;}
            if(fvt==s_->base+BoolFactVtable)out.booleanFacts[idx]=fact;else out.otherFacts[idx]=fact;
        }
    }
    return out;
}
int Reader::area() const{
    uint64_t mgr=0;uint16_t a=0;
    if(!rd(*s_,s_->base+AreaManager,mgr)||!pointerLike(mgr)||!rd(*s_,mgr+MgrArea,a)||a==0xffff)return -1;
    return a;
}
}
