// What players do with each other and the land for the fun of it (docs/design/party.md): whoever goes through a portal comes out of the one it leads to (portals.h), on foot, in the air and at
// the wheel; whoever stands before somebody who shoves flies (shove.h); and the strands the others hang on are seen. His own strand is a leap's (leap.h, mod_runtime_wild.cpp).
#include "runtime.h"
#include "runtime_headers.h"
#include "drivenative.h"
#include "forceart.h"
#include "icons.h"
#include "lampkinds.h"
#include "lamps.h"
#include "portals.h"
#include "shove.h"
#include "tether.h"
#include "pain.h"
#include "vehiclekinds.h"
#include "worldlight.h"
#include <algorithm>
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
using V3=std::array<double,3>;
constexpr double Deg=57.29577951308232,Middle=1,Chest=1.25,CarMiddle=1.3;                  // his middle over his feet, where a strand begins, and a vehicle's middle over its wheels
constexpr uint64_t RestMs=350,CarMs=900,GapMs=400,ShoveShownMs=20000;                       // out of one he is in none for so long; so long a vehicle is given its speed after it was put there; a longer gap between two looks was no way
double apart(const V3& a,const V3& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
}
struct Runtime::Party {
    unsigned run=0;std::string digest;bool stays=false;mod::forceart::Doors doors;            // of the job that is played or stands ready; stays: of the homes near him instead, while he plays none
    std::optional<V3> was;uint64_t wasAt=0,entity=0,restsUntil=0,flashAt=0;uint32_t flash=0;V3 speed{};unsigned passed=0;
    struct Car { uint64_t entity=0;uint8_t kind=0;V3 to{};std::array<float,3> v{};uint64_t until=0,there=0; };std::optional<Car> car;
    bool key=false;uint64_t shovedAt=0,flewAt=0,since=0,foesAt=0;unsigned shoves=0;                              // shoving: his key, when he last did it; since: when he could, for the words that say so
    struct Rope { uint16_t word=mod::shove::NoStrand;V3 to{};std::string on;mod::puppet::Transform rel; };std::map<uint64_t,Rope> ropes;std::vector<mod::overlay::Cord> cords;
    std::vector<mod::tether::One> tied;std::map<uint64_t,bool> stands;uint64_t stoodAt=0;std::optional<mod::leap::Tie> tie,edge;std::optional<V3> stood;bool hung=false;uint64_t ropeAt=0;mod::pain::Pain pain;uint64_t bloodAt=0,painSaid=0;unsigned pains=0;   // pain: his own losses, and what the others' took from him
      // tied together: everyone on his rope, who of them stood when that was last looked at, and what holds him
};
// Whether he may be moved now: not in a scene, a load, the air of a flight or somebody's vehicle.
bool Runtime::partyMay(uint64_t now){return inWorldNow()&&!inEvent&&!flyEditing&&!filmOn()&&!talkView()&&!beastSits()&&!rider.riding()&&!jobBack.left(now);}
void Runtime::tickParty(uint64_t now){
    partyBlind=0;                                                                             // (partyChase says so anew while it is so: whoever leaves the job in the dark has his keys again)
    partyCaught();
    using S=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool on=run&&(run->state()==S::Running||run->state()==S::Ready||run->state()==S::Held||run->state()==S::Suspended)&&mod::jobs::party(run->job());
    // Without a job it is the portals of the homes and the hub near him.
    if(const auto* stays=homesJob();(!on||run->state()==S::Ready)&&!jobBusy()&&stays&&mod::jobs::portalsOf(*stays)){
        if(!party||!party->stays||party->digest!=homesKey()){party=std::make_shared<Party>();party->stays=true;party->digest=homesKey();party->doors=mod::forceart::placeDoors(*stays);note(("PARTY "+std::to_string(party->doors.all.size()-1)+" portals in the places here\n").c_str());}
        partyLamps.clear();return;}
    if(!on||(party&&party->stays)){if(party){party.reset();partyLamps.clear();}if(!on)return;}
    if(!party)party=std::make_shared<Party>();
    auto& p=*party;if(p.run!=jobGlue->serial()||p.digest!=run->digest()){p=Party();p.run=jobGlue->serial();p.digest=run->digest();p.doors=mod::forceart::doors(run->job());if(!p.doors.all.empty())note(("PARTY "+std::to_string(p.doors.all.size())+" portals\n").c_str());}
    partyLamps.clear();const auto shoves=jobGlue->takeShoves();const auto pains=jobGlue->takePains();if(run->state()!=S::Running)return;   // (one that came while it did not go on is over)
    if(!p.since)p.since=now;
    partyChase(now);if(run->job().powers.pain)partyPain(now,pains);
    // What goes along with somebody stands while an enemy is beside it: whoever is with it has to deal with them first.
    if(!run->rolling().empty()&&now>=p.foesAt){p.foesAt=now+300;std::vector<FoeUp> foes;
        for(auto& r:run->rolling()){if(!r.roll.on())continue;
            if(foes.empty()&&r.with)foes=foesUp();
            const auto at=r.roll.at();bool on=false;for(auto& f:foes)on|=!f.hush&&std::hypot(f.at[0]-at[0],f.at[1]-at[1])<=(f.dead?25:mod::escort::HoldMetres)&&std::fabs(f.at[2]-at[2])<8;
            if(on!=r.held)note(("PARTY "+r.path+(on?" is held up\n":" can go on\n")).c_str());
            jobGlue->held(r.path,on);}}
    // Somebody shoved him: he flies, the way it was from them to him.
    for(const uint64_t by:shoves){if(now<p.flewAt+mod::shove::EveryMs/2)break;                   // several at once are one
        const auto me=anchorNow();const auto* s=shownOf(by);if(!me.pose.available||!s||!partyMay(now)||(localVehicle.riding&&localVehicle.at+1500>now))continue;
        const V3 at=me.pose.position,them=mod::puppet::fromState(s->render.state.position,s->render.state.yaw).position;
        if(!mod::shove::near(at,them)){note(("PARTY "+std::to_string(by)+" shoved him from "+std::to_string(int(apart(at,them)))+" m away: too far\n").c_str());continue;}
        p.flewAt=now;wildToss(at,mod::shove::thrown(at,them,run->job().powers.shove));cardsAt=0;note(("PARTY shoved by "+std::to_string(by)+"\n").c_str());}
    // And he shoves: the game's own key for a blow does it, or his own beside it.
    if(run->job().powers.shove){const bool busy=chatTyping.load()||statusOpen||listKey.load()||(finder&&finder->shown());const bool key=!busy&&(rawKeyDown('V')||(flyPad().buttons&0x8000));const bool pressed=key&&!p.key;p.key=key;
        if(pressed&&now>=p.shovedAt+mod::shove::EveryMs&&partyMay(now)&&!(localVehicle.riding&&localVehicle.at+1500>now))partyShove(now);}
}
// Shared pain: what he lost is said, and what the others lost he loses too, but for what keeps him alive.
void Runtime::partyPain(uint64_t now,const std::vector<std::pair<uint64_t,uint16_t>>& theirs){
    auto& p=*party;if(theirs.empty()&&now<p.bloodAt+100)return;
    p.bloodAt=now;if(!rescueReady())return;
    const auto me=anchorNow();const uint64_t status=me.entity&&inWorldNow()&&!inEvent?rescueApi->status(me.entity):0;float v=0,m=0;if(!status||!rescueApi->read(status,v,m)||!(m>0)){p.pain.step(now,std::nullopt);return;}
    if(const auto w=p.pain.step(now,double(v/m))){jobGlue->pain(*w);note(("PARTY he lost "+std::to_string(*w)+" thousandths of his blood: the others hear of it\n").c_str());}
    if(theirs.empty()||v<=0||godmode.isOn()||picksGive(mod::pickkinds::Id::Shield))return;
    double share=double(v/m);const double was=share;for(auto& [by,word]:theirs)share=mod::pain::left(share,mod::pain::partOf(word),jobGlue->runner()->job().powers.pain);
    if(was-share<.001)return;
    rescueApi->set(status,float(share*m));p.pain.took(was-share,now);++p.pains;const uint64_t by=theirs.back().first;const auto n=jobGlue->nameOf(by);
    note(("PARTY the pain of "+std::to_string(by)+" costs him "+std::to_string(int((was-share)*1000+.5))+" thousandths\n").c_str());
    if(now>p.painSaid+15000){p.painSaid=now;jobSay((n.empty()?std::string("Somebody"):n)+" is hurt, and so are you.");}}
// Who caught whom is said to everybody, the last one too, with whom it is over (live 2026-12-26: nobody was told of that one).
void Runtime::partyCaught(){
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run)return;
    const auto got=jobGlue->takeCatches();if(got.empty())return;
    using S=mod::jobs::State;const bool spread=run->chaseSpreads(),over=run->state()!=S::Running;const uint64_t self=jobGlue->self();const auto name=[&](uint64_t id){const auto n=jobGlue->nameOf(id);return n.empty()?std::string("Somebody"):n;};
    for(auto& [by,whom]:got){cardsAt=0;note(("PARTY "+std::to_string(by)+" caught "+std::to_string(whom)+"\n").c_str());
        jobSay(by==self?"You caught "+name(whom)+(spread||over?".":": you are free!"):whom!=self?name(by)+" caught "+name(whom)+".":name(by)+(over?" caught you.":spread?" caught you. Now you look for the others too.":" caught you. Now you catch!"));}}
// They catch each other: whoever catches goes about in a red light, and whoever seeks stands still in the dark until it begins.
void Runtime::partyChase(uint64_t now){
    const auto* run=jobGlue->runner();const auto c=run->chaseNow();if(!c.on)return;
    const uint64_t self=jobGlue->self();
    if(c.mine&&c.hide&&c.lead){sceneLock(now);partyBlind=now+c.lead;}
    const float day=mod::lampkinds::by(mod::lightkinds::bright(mod::worldlight::now()));
    const auto lamp=[&](uint64_t id,const V3& at){mod::lamps::Lamp x;x.at=at;x.at[2]+=1.9;x.colour={1.f,.16f,.10f};x.strength=mod::lampkinds::Tube*day;x.reach=10;partyLamps["chase/"+std::to_string(id)]=x;};
    if(c.lead)return;
    if(c.mine){if(const auto me=anchorNow();me.pose.available)lamp(self,me.pose.position);}
    for(const auto id:c.it)if(const auto* s=id==self?nullptr:shownOf(id);s&&s->visible)lamp(id,mod::puppet::fromState(s->render.state.position,s->render.state.yaw).position);}
void Runtime::partyShove(uint64_t now){
    auto& p=*party;const auto me=anchorNow();if(!me.pose.available)return;
    std::vector<std::pair<uint64_t,V3>> others;for(auto& s:othersShown)if(s.visible)others.push_back({s.id,mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position});
    const auto hit=mod::shove::before(me.pose.position,std::atan2(double(me.pose.rotation[3]),double(me.pose.rotation[4]))*Deg,others);
    if(hit.empty())return;
    p.shovedAt=now;++p.shoves;for(const auto id:hit)jobGlue->shove(id);
    note(("PARTY he shoves "+std::to_string(hit.size())+(hit.size()==1?" player\n":" players\n")).c_str());}
// Every frame: did the way since the last one lead through a portal? On his feet and in the air it is his middle that goes through, at the wheel the vehicle's.
void Runtime::partyFrame(uint64_t now){
    if(!party||!sampler)return;
    auto& p=*party;
    if(p.car){auto& c=*p.car;   // a vehicle that was put there keeps the speed it had: the game asks for it a frame or two later
        const auto pose=driveApi&&driveApi->pose?driveApi->pose(c.entity):std::nullopt;if(pose&&!c.there&&apart(pose->position,c.to)<9)c.there=now;
        if(!pose||now>c.until||(c.there&&now>c.there+120))p.car.reset();else if(c.there&&driveApi->setOwn)driveApi->setOwn(c.entity,c.kind,c.v,{0,0,0});}
    const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(p.doors.all.empty()||(p.stays?jobBusy():!run||run->state()!=mod::jobs::State::Running)||!partyMay(now)){p.was.reset();return;}
    const bool drives=localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now;const auto anchor=anchorNow();if(!anchor.entity){p.was.reset();return;}
    const uint64_t who=drives?localVehicle.entity:anchor.entity;V3 at{};std::array<double,9> rows{};
    if(drives){if(!driveReady()||!driveApi->pose)return;
        const auto pose=driveApi->pose(who);if(!pose)return;
        for(size_t i=0;i<9;++i)rows[i]=double(pose->rotation[i]);for(size_t i=0;i<3;++i)at[i]=pose->position[i]+rows[6+i]*CarMiddle;}
    else{const auto f=wildFlight();const auto pose=mod::puppet::readEntityPose(*sampler,anchor.entity);if(!pose.available||!pose.coherent)return;
        at=f?f->at:pose.position;at[2]+=Middle;const double yaw=f?f->yaw/Deg:std::atan2(double(pose.rotation[3]),double(pose.rotation[4]));rows={std::cos(yaw),-std::sin(yaw),0,std::sin(yaw),std::cos(yaw),0,0,0,1};}
    if(who!=p.entity||!p.was||now>p.wasAt+GapMs){p.entity=who;p.was=at;p.wasAt=now;p.speed={};return;}
    const V3 was=*p.was;const double dt=double(now-p.wasAt)/1000;if(now==p.wasAt)return;
    const auto flies=drives?std::nullopt:wildFlight();const auto quick=[](const V3& v){return std::sqrt(mod::portals::dot(v,v));};
    if(mod::portals::carried(was,at,dt,std::max(quick(p.speed),flies?quick(flies->speed):0))){p.was=at;p.wasAt=now;p.speed={};return;}   // put somewhere: he went through nothing on the way
    V3 speed{};for(size_t i=0;i<3;++i)speed[i]=(at[i]-was[i])/dt;
    for(size_t i=0;i<3;++i)p.speed[i]+=(speed[i]-p.speed[i])*std::min(1.,dt*20);                // (a frame is no measure: a stretch of them)
    p.was=at;p.wasAt=now;if(now<p.restsUntil||p.car)return;
    if(flies)p.speed=flies->speed;
    const auto o=mod::portals::through(p.doors.all,was,at,p.speed,std::atan2(rows[3],rows[4])*Deg,drives?CarMiddle:Middle);if(!o)return;
    ++p.passed;p.restsUntil=now+RestMs;p.was.reset();p.flashAt=now;p.flash=p.doors.tints[o->out];cardsAt=0;
    if(p.stays&&p.doors.all[o->out].id==mod::forceart::Beyond){homesThrough(p.doors.all[o->in].id,now);p.restsUntil=now+3000;return;}
    if(drives){const auto r=mod::portals::turned(*o,rows);mod::drivenative::Transform t;for(size_t i=0;i<9;++i)t.rotation[i]=float(r[i]);for(size_t i=0;i<3;++i)t.position[i]=o->at[i]-r[6+i]*CarMiddle;
        if(!driveApi->teleport||!driveApi->teleport(who,t)){note("PARTY the vehicle could not go through\n");return;}
        Party::Car c;c.entity=who;c.kind=localVehicle.kind;c.to=t.position;for(size_t i=0;i<3;++i)c.v[i]=float(o->speed[i]);c.until=now+CarMs;p.car=c;}
    else{V3 feet=o->at;feet[2]-=Middle;auto v=o->speed;
        // On its own feet somebody comes out at a run, with a little hop that takes them clear of the rim.
        if(!wildFlight())v[2]+=1.6;
        if(wildHeld())wildDrop();
        mod::puppet::Transform t;t.position=feet;t.rotation=mod::puppet::turned(o->yaw/Deg);if(!movePorter(t,false)){noteLimited("portal-move",5000,"PARTY he could not go through");return;}
        wildToss(feet,v);cameraBehind(&t.rotation);behindAt=now+120;}
    note(("PARTY through portal "+p.doors.all[o->in].id+" out of "+p.doors.all[o->out].id+(drives?" at the wheel":"")+", "+std::to_string(int(std::sqrt(mod::portals::dot(o->speed,o->speed))*3.6))+" km/h\n").c_str());}
// Tied together: who is on the rope with him (in a match with sides his own side), and where it is held if he falls now. Where the others are is where they are seen.
std::optional<mod::leap::Tie> Runtime::partyTie(uint64_t now,const std::array<double,3>& here,const mod::leap::World& world,double dt){
    auto& p=*party;const auto* run=jobGlue?jobGlue->runner():nullptr;const unsigned metres=run?run->job().powers.tied:0;p.tied.clear();
    if(!metres||run->state()!=mod::jobs::State::Running||!world.ground||!partyMay(now)){p.tie.reset();return std::nullopt;}
    const uint64_t self=jobGlue->self();const unsigned mine=run->side(self);const bool look=now>=p.stoodAt+120;if(look)p.stoodAt=now;
    p.tied.push_back({self,here,true,false});
    for(auto& [id,at]:run->beside()){if(run->sides()&&run->side(id)!=mine)continue;
        const auto* s=shownOf(id);if(!s||!s->visible)continue;
        const auto& q=s->render.state;mod::tether::One o;o.id=id;o.at=mod::puppet::fromState(q.position,q.yaw).position;o.seated=(q.flags&(ds::Vehicle|ds::Passenger))!=0;
        if(look||!p.stands.count(id)){const auto z=world.ground(o.at[0],o.at[1],o.at[2]+.5);p.stands[id]=z&&o.at[2]-*z<1.2&&!(q.flags&(ds::Down|ds::Caught));}
        o.stands=p.stands[id];p.tied.push_back(o);}
    p.tied=mod::tether::line(p.tied);auto t=mod::tether::holds(p.tied,self,metres);
    // They are seen some moments apart, and what he hangs from must not jump: it goes after them.
    if(t&&p.tie&&apart(t->to,p.tie->to)<3){const double k=std::min(1.,dt*12);for(size_t i=0;i<3;++i)t->to[i]=p.tie->to[i]+(t->to[i]-p.tie->to[i])*k;}
    p.tie=t;
    // Off an edge with something solid between them: the rope lies over that edge, as long as he hangs.
    if(!wildHeld()){p.edge.reset();p.hung=false;if(const auto z=world.ground(here[0],here[1],here[2]+.5);z&&here[2]-*z<.4)p.stood=here;}
    else if(t&&wildRoped()&&!p.edge&&p.stood&&(look||!p.hung)){const auto e=mod::tether::bent(*t,*p.stood,here,[&](const V3& a,const V3& b){return world.hit&&world.hit(a,b).has_value();});p.hung=true;if(e.onto)p.edge=e;if(p.edge)note(("PARTY the rope lies over an edge, "+std::to_string(int(p.edge->metres*10))+" dm of it left\n").c_str());}
    if(t&&wildRoped()&&p.edge)return p.edge;
    return t;}
// The strands that are seen: his own, and the others' to where their games say they hold. How far that is this game sees for itself, once.
std::vector<mod::overlay::Cord> Runtime::partyCords(){
    std::vector<mod::overlay::Cord> v;if(const auto c=wildCord())v.push_back(*c);
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!party||!run||run->state()!=mod::jobs::State::Running)return v;
    auto& p=*party;const auto ray=rays();
    for(auto& [id,word]:jobGlue->strands()){auto& r=p.ropes[id];const auto* s=shownOf(id);if(word==mod::shove::NoStrand||!s||!s->visible){r.word=mod::shove::NoStrand;continue;}
        V3 from=mod::puppet::fromState(s->render.state.position,s->render.state.yaw).position;from[2]+=Chest;
        if(r.word!=word){const auto [yaw,up]=mod::shove::strandWay(word);const auto h=mod::field::heading(yaw,up);const double most=std::max(20u,run->job().powers.strand);r.word=word;r.to={from[0]+h[0]*most,from[1]+h[1]*most,from[2]+h[2]*most};
            if(ray)if(const auto hits=ray(from,r.to,mod::groundz::WalkLayer))for(auto& q:*hits)if(apart(from,q.at)<apart(from,r.to)&&apart(from,q.at)>2)r.to=q.at;
            r.on=moversMet(from,r.to);mod::puppet::Transform t;t.position=r.to;t.rotation=mod::puppet::turned(0);if(const auto* is=r.on.empty()?nullptr:moversIs(r.on))r.rel=mod::motion::on(*is,t);}
        if(const auto* is=r.on.empty()?nullptr:moversIs(r.on))r.to=mod::motion::from(*is,r.rel).position;
        mod::overlay::Cord c;c.from=from;c.to=r.to;v.push_back(c);}
    // The rope from one to the next: everybody's, his own side's in the light and the others' too.
    if(const unsigned metres=run->job().powers.tied){std::map<unsigned,std::vector<mod::tether::One>> ropes;const auto me=anchorNow();const auto flight=wildFlight();
        if(me.pose.available&&!(localVehicle.riding&&localVehicle.at+1500>mod::nowMs()))ropes[run->side()].push_back({jobGlue->self(),flight?flight->at:me.pose.position});
        for(auto& [id,at]:run->beside())if(const auto* s=shownOf(id);s&&s->visible&&!(s->render.state.flags&(ds::Vehicle|ds::Passenger)))ropes[run->sides()?run->side(id):run->side()].push_back({id,mod::puppet::fromState(s->render.state.position,s->render.state.yaw).position});
        for(auto& [side,all]:ropes){const auto line=mod::tether::line(all);for(size_t i=1;i<line.size();++i)if(mod::tether::tied(line[i-1],line[i],metres)){
            mod::overlay::Cord c;c.from=line[i-1].at;c.to=line[i].at;c.from[2]+=mod::tether::Hand;c.to[2]+=mod::tether::Hand;c.metres=metres;c.width=2.4f;c.color=mod::tether::apart(c.from,c.to)>metres-.5?0xff5ad1ff:0xffb4d8e8;v.push_back(c);}}}
    return v;}
bool Runtime::partyPaint(mod::overlay::Scene& scene,std::string& key){
    if(!party)return false;
    auto& p=*party;const uint64_t now=mod::nowMs();bool any=false;const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(p.flashAt&&now<=p.flashAt+350&&!filmOn()){const double at=mod::overlay::clock()+(double(p.flashAt)-double(now))/1000;auto& f=scene.film;f.on=true;f.from=at-.05;f.cut=f.end=at;scene.play=true;key+="+portal|"+std::to_string(p.flashAt);any=true;}
    if(run)if(const auto c=run->chaseNow();c.on){
        if(partyBlind>now&&c.mine&&c.hide&&c.lead){auto& b=scene.blind;b.on=true;b.until=mod::overlay::clock()+double(partyBlind-now)/1000;b.text=c.free==1?"One of them is hiding":std::to_string(c.free)+" of them are hiding";scene.play=true;key+="+blind|"+std::to_string(partyBlind/1000);any=true;}
        // Who catches, for everybody to see from afar; in hide and seek only their light says it.
        if(!c.hide&&!c.lead)for(const auto id:c.it)if(const auto* s=id==jobGlue->self()?nullptr:shownOf(id);s&&s->visible){const V3 at=mod::puppet::fromState(s->render.state.position,s->render.state.yaw).position;
            mod::overlay::Ring g;g.at=at;g.at[2]+=.06;g.radius=1.1f;g.color=0xff7881ff;g.width=3;g.wall=1.2f;g.strong=true;scene.rings.push_back(g);mod::overlay::Line up;up.color=0x907881ff;up.width=3;up.points={{at[0],at[1],at[2]+2.4},{at[0],at[1],at[2]+14}};scene.lines.push_back(up);any=true;}}
    if(run&&run->state()==mod::jobs::State::Running&&run->job().powers.shove&&!p.shoves&&p.since&&now<p.since+ShoveShownMs&&!(localVehicle.riding&&localVehicle.at+1500>now)){const bool pad=flyPad().buttons||false;scene.keys.push_back({pad?"Y":"V","Shove whoever stands before you"});any=true;}
    if(run&&run->state()==mod::jobs::State::Running&&run->job().powers.tied&&!filmOn()){scene.play=any=true;const bool pad=flyPad().buttons||false;
        if(wildRoped()){if(!p.ropeAt)p.ropeAt=now;if(now<p.ropeAt+60000)scene.keys.push_back({pad?"Stick":"W S","Up and down the rope"});}}
    return any;}
// For the tools: how often he went through, and whose strands are seen.
std::string Runtime::partyStatus() const {
    if(!party)return "null";
    const auto c=wildCord();char b[200];std::snprintf(b,sizeof b,"{\"portals\":%zu,\"passed\":%u,\"shoves\":%u,\"strand\":%s,\"strands\":%zu,\"rope\":%s,\"tied\":%zu,\"pains\":%u}",party->doors.all.size(),party->passed,party->shoves,c?"true":"false",size_t(std::count_if(party->ropes.begin(),party->ropes.end(),[](const auto& r){return r.second.word!=mod::shove::NoStrand;})),wildRoped()?"true":"false",party->tied.size(),party->pains);
    std::string o=b;const auto* run=jobGlue?jobGlue->runner():nullptr;if(run&&!run->rolling().empty()){o.pop_back();o+=",\"rolls\":[";bool any=false;
        for(auto& r:run->rolling())if(r.roll.on()){std::snprintf(b,sizeof b,"%s{\"path\":\"%s\",\"metres\":%.2f,\"left\":%.2f,\"with\":%zu,\"held\":%s}",any?",":"",r.path.c_str(),r.roll.metres(),r.roll.left(),r.with,r.held?"true":"false");o+=b;any=true;}
        o+="]}";}
    return o;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
