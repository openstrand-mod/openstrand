// Other players drawn as the characters they chose (docs/design/character-choice.md stage 3: spawn, validate, remove, place).
// Driven from the presence tick (tickOthers), before the bodies are driven: for every shown player the wanted character is
// decided (character_rules.h: the player's pick, the debounce, the budget), charbody.h makes and places the bodies, and a
// player whose character body is shown has their Sam body hidden (their Want's goal cleared). The body is posed by tickCharacterPoses (charpose.h).
// Nothing happens unless a player is wanted as a character other than Sam, which with the default settings nobody is.
#include "runtime_characters.h"
#include "runtime_others.h"
#include "runtime_charlooks.h"
#include "carry_place.h"
#include "othervehicles.h"
#include "commands.h"
#include "cutstate.h"
#include "selfview.h"
#include <cmath>
namespace mod_runtime {
namespace {
// ---- What a player chose and what this game allows ----
// The character a player chose: the id of their character event (charwire.h), when one arrived.
std::optional<uint8_t> characterEvent(const mod::others::Shown& s){return s.character;}
// The server rule `characters` as the launcher wrote it: one that does not parse allows only Sam (the safe reading).
characters::Rule serverRule(const std::string& text){characters::Rule r;std::string why;if(!characters::parseRule(text,r,why))r.kind=characters::Rule::Kind::SamOnly;return r;}
// ---------------------------------------------------------------------------------------------------------------------
double dist(const std::array<double,3>& a,const std::array<double,3>& b){
    return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
// `character <player id | all> <key> <stamp>`: the lab forces that character for that player (every shown player with all).
// `sam` or `off` as the key clears it. A key that is not in the table is refused. The body must still load and validate.
void Runtime::takeCharacterCommand(){
    auto& st=*charState;
    if(!commandWaiting(characterCommand))return;
    const auto text=takeCommand(characterCommand);
    const auto args=mod::commands::arguments(text,"character",mod::runStamp());
    std::string who,key;
    if(args){const size_t sp=args->find(' ');if(sp!=std::string::npos&&args->find(' ',sp+1)==std::string::npos){who=args->substr(0,sp);key=args->substr(sp+1);}}
    if(who.empty()||key.empty()){note("CHARACTER ignored malformed or foreign command (character <player id|all> <key> <stamp>)\n");return;}
    uint8_t id=0;
    if(key=="off"||key=="sam")id=0;
    else if(const characters::Body* b=characters::findByKey(key.c_str()))id=b->id;
    else{note(("CHARACTER refused the command: no character '"+key+"' in the table\n").c_str());return;}
    if(who=="all"){st.forcedAll=id;if(!id)st.forced.clear();}
    else{
        char* end=nullptr;const unsigned long long player=std::strtoull(who.c_str(),&end,10);
        if(who.empty()||*end||!player){note(("CHARACTER refused the command: '"+who+"' is not a player id or all\n").c_str());return;}
        if(id)st.forced[player]=id;else st.forced.erase(player);}
    note(("CHARACTER lab: "+who+" is drawn as "+(id?key:std::string("what they chose"))+"\n").c_str());
}
void Runtime::charMenu(bool away){
    charState->cargoMenu=false;if(!away||!sampler)return;
    const auto r=mod::cutstate::read(*sampler,0);charState->cargoMenu=r.gsKnown&&mod::selfview::onlyCargoMenu(r.gs);
}
bool Runtime::charGearStays(uint64_t player){return charState->cargoMenu&&charWears(player)!=0;}
uint64_t Runtime::charWears(uint64_t player){
    if(const uint64_t e=charBodyOf(player))return e;
    // Hidden for now (this player's own menu, or the tick it comes back in): the body that wears it already.
    const auto* m=gears?gears->of(player):nullptr;const uint64_t e=m&&charState->bodies?charState->bodies->entity(player):0;
    return e&&m->body()==e?e:0;
}
uint64_t Runtime::charBodyOf(uint64_t player){
    auto& st=*charState;
    return st.bodies&&st.bodies->samHidden(player)?st.bodies->entity(player):0;
}
void Runtime::tickCharacters(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
    auto& st=*charState;
    st.armed=false;
    takeCharacterCommand();
    auto& wants=othersState->othersPlan.wants;
    std::map<uint64_t,const mod::others::Shown*> byId;
    for(const auto& s:othersShown)byId[s.id]=&s;
    // The numbers of config.json (section 3.9), as the budget, the debounce and the bodies read them.
    {mod::characterrules::Settings s;
     s.showCharacters=config.showCharacters;s.bodies=config.characterBodies;s.kinds=config.characterKinds;s.metres=config.characterMetres;
     s.holdS=config.characterHoldS;s.stableMs=config.characterStableMs;s.retries=config.characterRetries;s.retryS=config.characterRetryS;
     s.loadMs=config.characterLoadMs;s.hideS=config.characterHideS;
     st.planner.settings(s);}
    // An event (not Photo Mode, which keeps the bodies frozen) takes every body away; a pick, a hold or a
    // retry does not outlive it, and the remake waits for the quiet time (charbody.h).
    // Only a load, a private room, a long scene and a game over do: at the cargo menu, a terminal or a short scene (the self view's own
    // rule, selfview.h) the bodies stay, hidden, and a friend is back as himself the moment it ends.
    const bool inEvent=event&&!photoGuard.paused();bool away=inEvent;
    if(inEvent&&anchor.entity){const auto r=mod::cutstate::read(*sampler,0);
        namespace sv=mod::selfview;
        if(r.gsKnown&&!(r.gs&(sv::GsLoad|sv::GsRoom|sv::GsCutscene|sv::GsOver)))away=false;}
    st.hushed=inEvent&&!away;
    mod::charplan::Frame frame;frame.now=now;frame.world=anchor.entity;frame.event=away;frame.hushed=st.hushed;
    frame.showCharacters=config.showCharacters;frame.rule=serverRule(config.characters);
    if(anchor.pose.available)frame.here=mod::puppet::transform(anchor.pose).position;
    std::vector<mod::charplan::Player> players;players.reserve(wants.size());
    for(const auto& w:wants){
        mod::charplan::Player p;p.id=w.key;
        auto s=byId.find(w.key);
        if(s!=byId.end())p.chose=characterEvent(*s->second);
        if(w.goal)p.goal=*w.goal;
        auto f=st.forced.find(w.key);
        p.forced=f!=st.forced.end()?f->second:st.forcedAll;
        players.push_back(p);
    }
    std::vector<mod::charbody::Want> asked=st.planner.plan(frame,players);
    bool any=false;for(const auto& a:asked)if(a.id!=characters::SamId)any=true;
    st.waiting.clear();if(st.hushed)for(const auto& a:asked)if(a.id!=characters::SamId)st.waiting.push_back(a.player);
    // Nothing is wanted as a character and nothing is made: nothing happens at all.
    if(!any&&(!st.bodies||st.bodies->size()==0)){st.glides.clear();return;}
    if(!st.bodies&&!st.tried){
        st.tried=true;
        try{
            auto api=mod::charbody::nativeApi(*sampler,[this]{return charState->porter;},[this](const std::string& r){note(r.c_str());},[this]{return processMb();});
            // The pose registration of a body goes first (before its entity is freed), and a new world forgets them too.
            api.detach=[this](uint64_t entity){charGearDetach(*this,entity);if(charState->poser)charState->poser->detach(entity);};   // its gear copies come off first (stage 7)
            auto forget=api.forgetWorld;
            api.forgetWorld=[this,forget]{if(charState->poser)charState->poser->forget();if(forget)forget();};
            st.bodies=std::make_unique<mod::charbody::Bodies>(std::move(api),st.planner.settings(),[this](const std::string& r){note(r.c_str());});
            note("CHARACTER bodies ready: other players can be drawn as the characters they chose (unposed)\n");
        }catch(const std::exception& e){note((std::string("CHARACTER unavailable: ")+e.what()+" (every player stays Sam)\n").c_str());}
    }
    if(!st.bodies)return;
    st.porter=anchor.entity;
    mod::charbody::Context ctx;ctx.now=now;ctx.world=anchor.entity;
    ctx.stopped=(event||cache.gated)||!anchor.entity;
    ctx.event=inEvent;   // (hushed: none is begun; those there are stay, hidden)
#ifndef MOD_LIVE_BODIES_TICK_ONLY
    // Each body's place of this tick goes on its line, and the body where the line is now; the frames until the next tick go on from there.
    const double t=double(mod::nowUs())/1000;
    st.delay.tick(t);const double shownAt=st.delay.shown(t);
    for(auto& a:asked){
        const auto s=byId.find(a.player);
        const bool carried=(carryLink.role()==mod::carryplayer::Role::Carrying||carryLink.role()==mod::carryplayer::Role::Carried)&&carryLink.other()==a.player;
        const bool riding=s!=byId.end()&&(s->second->render.state.vehicle||(s->second->render.state.flags&(ds::Vehicle|ds::Passenger)));
        if(a.id==characters::SamId||!a.shown||ctx.stopped||carried){st.glides.erase(a.player);continue;}
        std::optional<mod::puppet::Transform> seat;const auto mount=s==byId.end()?std::nullopt:mountOf(*s->second);
#ifndef MOD_LIVE_RIDERS_TICK_ONLY   // a live "before" build: riders placed in the tick only
        if(riding&&!mount)seat=riderAt(a.player,s->second->render.state,false);
#endif
        if(riding&&!mount&&!seat&&!beastPack){st.glides.erase(a.player);continue;}   // no vehicle of theirs drawn here: placed in the tick, as before (a monster that is not here: along his line)
        auto& g=st.glides[a.player];g.mount=mount.has_value();g.ride=!mount&&seat.has_value();
        if(mount){g.place=mod::glide::Places();a.at=*mount;}else if(seat)a.at=*seat;else{g.place.push(t,a.at);a.at=moversOn(g.place.at(shownAt),a.player,st.delay.ms());}
        g.packRel=packAgainst(a.player,st.bodies->shownEntity(a.player));}
    for(auto it=st.glides.begin();it!=st.glides.end();){bool here=false;for(const auto& a:asked)here|=a.player==it->first;if(here)++it;else it=st.glides.erase(it);}
    st.tickAt=now;st.armed=!ctx.stopped&&!inEvent;
#endif
    st.bodies->tick(ctx,asked);
    for(const auto& [player,g]:st.glides)if(const uint64_t e=st.bodies->shownEntity(player))updateEveryFrame(e,st.rated[player],"a player's character");
    // A shown character body: the Sam body of that player is hidden (their goal cleared), and comes back the tick it goes.
    for(auto& w:wants)if(st.bodies->samHidden(w.key)){w.goal=nullptr;w.sample=nullptr;}
    const std::array<size_t,4> state{{st.planner.wanted(),st.planner.chosen(),st.bodies->size(),st.bodies->live()}};
    if(state!=st.noted&&now-st.notedAt>=2000){st.noted=state;st.notedAt=now;
        note(("CHARACTER wanted "+std::to_string(state[0])+" budget "+std::to_string(state[1])+" bodies "+std::to_string(state[2])+" shown "+std::to_string(state[3])+(away?" (an event is on)":st.hushed?" (hidden: a menu or a scene is on)":"")+"\n").c_str());}
}
std::optional<mod::puppet::Transform> Runtime::packAgainst(uint64_t key,uint64_t body){
    const uint64_t pack=body&&gears&&stacks&&sampler?gears->copyAt(key,"HLP_Backpack"):0;
    if(!pack)return std::nullopt;
    const auto b=mod::puppet::readEntityPose(*sampler,body),k=packPose(pack,body);
    if(!b.available||!b.coherent||!k.available||!k.coherent)return std::nullopt;
    return mod::carryplace::relative(mod::puppet::transform(b),mod::puppet::transform(k));}
void Runtime::updateEveryFrame(uint64_t body,uint64_t& done,const char* who){
    if(!body||body==done||!perfCallsUsable())return;
    done=body;
#if defined(_WIN32) && !defined(MOD_LIVE_BODIES_TICK_ONLY)
    constexpr uint8_t EveryFrame=6;                                // Entity::SetUpdateFrequency's 240 Hz (0..6 = 10/15/30/60/120/144/240)
    using mod::game::Entity::UpdateRate,mod::game::Entity::SetUpdateRate;
    uint8_t rate=0;
    if(sampler->read(body+UpdateRate,&rate,1)&&rate!=EveryFrame){reinterpret_cast<void(*)(uint64_t,uint8_t)>(sampler->base+SetUpdateRate)(body,EveryFrame);
        note((std::string("CHARACTER ")+who+" updates in every frame (its own rate was step "+std::to_string(int(rate))+" of 6)\n").c_str());}
#else
    (void)who;
#endif
}
void Runtime::charactersCases(){
    auto& st=*charState;
    if(!st.armed||!stacks||!sampler||!st.bodies||photoGuard.paused())return;
    for(auto& [player,g]:st.glides){
        const uint64_t body=st.bodies->shownEntity(player);
        if(!body||!g.packRel)continue;
        const auto b=mod::puppet::readEntityPose(*sampler,body);
        if(b.available&&b.coherent)stacks->follow(player,mod::carryplace::compose(mod::puppet::transform(b),*g.packRel));}
}
// Every game frame between two ticks (mod_game_thread_frame; game thread). Nothing is decided: the bodies the tick left shown go on
// along their lines, with their pose, the carrier of their skeleton and the cases on their back.
void Runtime::charactersFrame(bool mounted){
    auto& st=*charState;
    if(!st.armed||st.glides.empty()||!sampler||!st.bodies||photoGuard.paused())return;
    if(mod::nowMs()-st.tickAt>500||mod::puppet::readLocalAnchor(*sampler).entity!=st.porter)return;   // no tick for long, or another world: the next tick decides
    const double shownAt=st.delay.shown(double(mod::nowUs())/1000);
    for(auto& [player,g]:st.glides){
        const uint64_t body=st.bodies->shownEntity(player);
        if(!body||g.mount!=mounted||(!g.ride&&!g.mount&&g.place.empty()))continue;
        mod::puppet::Transform at;
        if(g.mount){const auto* s=shownOf(player);const auto seat=s?mountOf(*s):std::nullopt;if(!seat)continue;at=*seat;}
        else if(g.ride){const auto* s=shownOf(player);mod::puppet::Transform exact;const auto seat=s?riderAt(player,s->render.state,false,&exact):std::nullopt;if(!seat)continue;at=*seat;meterRider(body,exact);}
        else at=moversOn(g.place.at(shownAt),player,st.delay.ms());
        g.packRel=packAgainst(player,body);
        if(!st.bodies->follow(player,at))continue;
        const uint64_t carrier=charCarrierOf(player);
        auto& looks=*charLooksState;
        if(carrier&&looks.spawn&&looks.spawn->place&&looks.spawn->alive&&looks.spawn->alive(carrier))looks.spawn->place(carrier,at);
        if(const auto p=g.pose.at(shownAt);p.a&&g.weight>0){
            mod::enemypose::Snapshot snap;
            if(mod::skeleton::toSnapshot(mod::skeleton::blend(*p.a,p.b,p.fraction),body,g.weight,snap)&&characterPoseBoard().publish(body,snap)&&carrier){
                snap.entity=carrier;characterPoseBoard().publish(carrier,snap);}}
        if(g.packRel&&stacks)stacks->follow(player,mod::carryplace::compose(at,*g.packRel));}
}
// The other players drawn as Sam (others.h): the game's double goes to its mover target in the frame after it is set, so a target
// set only by the tick moved the body in steps of 50 ms (live 2026-12-21: 16 moves a second at 58 frames a second, 17 m away). Each
// goal goes on a line instead, the tick drives the body to where the line is now, and othersFrame moves it on in every frame.
void Runtime::othersGlide(const mod::puppet::Anchor& anchor,bool stopped){
    auto& st=*othersState;auto& wants=st.othersPlan.wants;
#ifdef MOD_LIVE_BODIES_TICK_ONLY
    (void)anchor;(void)stopped;st.glides.clear();st.armed=false;return;
#endif
    if(stopped||photoGuard.paused()||!otherBodies){st.glides.clear();st.armed=false;return;}
    const double t=double(mod::nowUs())/1000;
    st.delay.tick(t);const double shownAt=st.delay.shown(t);
    std::set<uint64_t> here;
    for(auto& w:wants){
        const auto s=std::find_if(othersShown.begin(),othersShown.end(),[&](const auto& o){return o.id==w.key;});
        const bool carried=(carryLink.role()==mod::carryplayer::Role::Carrying||carryLink.role()==mod::carryplayer::Role::Carried)&&carryLink.other()==w.key;
        const bool riding=s!=othersShown.end()&&(s->render.state.vehicle||(s->render.state.flags&(ds::Vehicle|ds::Passenger)));
        if(!w.goal||w.freeze||w.grace||carried)continue;
        const auto mount=s==othersShown.end()?std::nullopt:mountOf(*s);
        std::optional<mod::puppet::Transform> seat;
#ifndef MOD_LIVE_RIDERS_TICK_ONLY   // a live "before" build: riders placed in the tick only
        if(riding&&!mount)seat=riderAt(w.key,s->render.state,true);
#endif
        if(riding&&!mount&&!seat&&!beastPack)continue;   // no vehicle of theirs drawn here: driven to their place in the tick, as before
        auto& g=st.glides[w.key];here.insert(w.key);g.mount=mount.has_value();g.ride=!mount&&seat.has_value();
        if(mount){g.place=mod::glide::Places();g.shown=*mount;}else if(seat)g.shown=*seat;else{g.place.push(t,*w.goal);g.shown=moversOn(g.place.at(shownAt),w.key,st.delay.ms());}
        w.goal=&g.shown;   // the pointer stays valid until drive() returns (others.h Want)
        const uint64_t body=otherBodies->entity(w.key);
        g.packRel=packAgainst(w.key,body);
        updateEveryFrame(body,st.rated[w.key],"a player's Sam body");
    }
    for(auto it=st.glides.begin();it!=st.glides.end();)if(here.count(it->first))++it;else it=st.glides.erase(it);
    for(auto it=st.rated.begin();it!=st.rated.end();)if(here.count(it->first))++it;else it=st.rated.erase(it);
    st.tickAt=mod::nowMs();st.porter=anchor.entity;st.armed=!st.glides.empty();
}
void Runtime::othersFrame(bool mounted){
    auto& st=*othersState;
    if(!st.armed||st.glides.empty()||!sampler||!otherBodies||photoGuard.paused())return;
    if(mod::nowMs()-st.tickAt>500||mod::puppet::readLocalAnchor(*sampler).entity!=st.porter)return;   // no tick for long, or another world: the next tick decides
    const double shownAt=st.delay.shown(double(mod::nowUs())/1000);
    for(auto& [key,g]:st.glides){
        const uint64_t body=otherBodies->entity(key);
        if(!body||g.mount!=mounted||(!g.ride&&!g.mount&&g.place.empty()))continue;
        mod::puppet::Transform at;
        if(g.mount){const auto* s=shownOf(key);const auto seat=s?mountOf(*s):std::nullopt;if(!seat)continue;at=g.shown=*seat;}
        else if(g.ride){const auto* s=shownOf(key);mod::puppet::Transform exact;const auto seat=s?riderAt(key,s->render.state,true,&exact):std::nullopt;if(!seat)continue;at=*seat;meterRider(body,exact);}
        else at=moversOn(g.place.at(shownAt),key,st.delay.ms());
        g.packRel=packAgainst(key,body);
        if(!otherBodies->follow(key,at))continue;
        if(g.packRel&&stacks)stacks->follow(key,mod::carryplace::compose(at,*g.packRel));}
}
// On a monster that somebody leads (mod_runtime_beast.cpp): his seat on its copy here.
std::optional<mod::puppet::Transform> Runtime::mountOf(const mod::others::Shown& s){
    if(!beastPack)return std::nullopt;
    return beastRiderAt(s.id,(s.render.state.flags&ds::Passenger)&&!s.render.state.vehicle,mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position);}
// In every frame, once those have been moved (wildFrame).
void Runtime::beastRiders(){if(beastPack){othersFrame(true);charactersFrame(true);}}
// Other players who ride (rideseat.h). Live 2026-12-21, before: in the driver's game his passenger 5 to 7 m behind the truck, in the
// passenger's the driver 1.8 m ahead of his seat, both moved 16 times a second beside a truck moved in every frame.
std::vector<Runtime::RiderVehicle> Runtime::riderVehicles(){
    std::vector<RiderVehicle> out;
    if(localVehicle.riding&&localVehicle.entity&&localVehicle.kind&&mod::nowMs()<localVehicle.at+1500)out.push_back({localVehicle.entity,localVehicle.kind,0,std::nullopt});   // a read this late: maybe no vehicle there now
    for(const auto& [player,entity]:driveEntities){const auto d=driveSlots.find(player);if(d!=driveSlots.end()&&d->second.kind)out.push_back({entity,d->second.kind,player,std::nullopt});}
    if(fleet)for(const auto& v:fleet->vehicles())if(v.entity&&v.kind&&!driveEntities.count(v.id)){
        mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;   // where the mod last put it (its entity's pose lags that while it is driven)
        out.push_back({v.entity,v.kind,v.id,t});}
    return out;}
const mod::others::Shown* Runtime::shownOf(uint64_t player) const {
    for(const auto& s:othersShown)if(s.id==player)return &s;
    return nullptr;}
void Runtime::meterRider(uint64_t body,const mod::puppet::Transform& exact){
    const auto p=mod::puppet::readEntityPose(*sampler,body);if(!p.available||!p.coherent)return;
    double d=0;for(size_t k=0;k<3;++k)d+=(p.position[k]-exact.position[k])*(p.position[k]-exact.position[k]);
    rideMeter.add(std::sqrt(d));}
void Runtime::ridersFrame(){
    if(rideMeter.size()&&mod::nowMs()-rideMeterAt>=10000){
        rideMeterAt=mod::nowMs();const auto r=rideMeter.take();char b[200];
        snprintf(b,sizeof b,"RIDERS seat as drawn: %zu frames, median %.1f cm, 90%% %.1f cm, most %.1f cm\n",r.frames,r.median*100,r.p90*100,r.most*100);note(b);
        const auto m=rideMatch.take();
        if(m.frames||rideMatchMissed){snprintf(b,sizeof b,"RIDERS passengers' samples to their seat's path: %zu frames, median %.1f cm, 90%% %.1f cm, most %.1f cm, %d not near it\n",m.frames,m.median*100,m.p90*100,m.most*100,rideMatchMissed);note(b);}
        rideMatchMissed=0;}
    bool any=peopleRide;
    for(const auto& s:othersShown)any|=s.render.state.vehicle||(s.render.state.flags&(ds::Vehicle|ds::Passenger));
    // As othersFrame and charactersFrame: nothing while Photo Mode holds the bodies, nor in another world (a reload: the entities read
    // before may be gone).
    const uint64_t porter=sampler?mod::puppet::readLocalAnchor(*sampler).entity:0;
    if(!any||!sampler||photoGuard.paused()||!porter||porter!=ridePorter){rideTracks.clear();riderSeats.clear();riderSamples.clear();rideFrameAt=0;ridePorter=porter;return;}
    const double t=double(mod::nowUs())/1000;std::set<uint64_t> listed,drawn;
    if(rideFrameAt>0&&t>rideFrameAt)rideFrameMs=.9*rideFrameMs+.1*std::min(100.,t-rideFrameAt);   // the lead (rideseat::ahead)
    rideFrameAt=t;
    for(const auto& v:riderVehicles()){
        listed.insert(v.entity);
        mod::puppet::Transform pose;
        if(mod::rideseat::placedUsable(v.placed))pose=*v.placed;
        else{
            const auto p=mod::puppet::readEntityPose(*sampler,v.entity);
            if(!p.available||!p.coherent)continue;   // kept a while (rideseat::MissedMs): one torn read is no vehicle gone
            pose=mod::puppet::transform(p);}
        auto& track=rideTracks[v.entity];
        track.push(t,pose);}
    for(auto it=rideTracks.begin();it!=rideTracks.end();)
        if(listed.count(it->first)&&!it->second.empty()&&t-it->second.newestAt()<=mod::rideseat::MissedMs){drawn.insert(it->first);++it;}else it=rideTracks.erase(it);
    for(auto it=riderSeats.begin();it!=riderSeats.end();){const auto* s=shownOf(it->first);const auto h=it->second.held();
        if(s&&(s->render.state.flags&ds::Passenger)&&h&&drawn.count(h->vehicle))++it;else{riderSamples.erase(it->first);it=riderSeats.erase(it);}}
}
std::optional<mod::puppet::Transform> Runtime::riderAt(uint64_t player,const ds::State& st,bool aheadOne,mod::puppet::Transform* exact){
    using mod::rideseat::Vec;
    const bool passenger=(st.flags&ds::Passenger)!=0;
    const auto p=mod::puppet::fromState(st.position,st.yaw).position;
    uint64_t in=0;Vec seat{};
    if(!passenger&&st.vehicle){   // a driver: in his own vehicle as drawn here, where his own game says he sits in it
        // The follower that copies his drive in every frame comes first; the per-tick display vehicle only without one.
        const auto f=driveEntities.find(player);
        const auto slot=driveSlots.find(player);
        if(f!=driveEntities.end()&&rideTracks.count(f->second)&&slot!=driveSlots.end()&&slot->second.kind==st.vehicle)in=f->second;
        else for(const auto& v:riderVehicles())if(v.owner==player&&v.kind==st.vehicle&&rideTracks.count(v.entity))in=v.entity;
        if(!in)return std::nullopt;
        seat=mod::rideseat::driverSeat(mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles),p);
        if(seat[0]*seat[0]+seat[1]*seat[1]+seat[2]*seat[2]>mod::rideseat::DriverReachMetres*mod::rideseat::DriverReachMetres)return std::nullopt;
    }else if(passenger){   // a passenger: the place of a vehicle drawn here that its path brings to where he is
        auto& seating=riderSeats[player];const auto held=seating.held();
        const auto last=riderSamples.find(player);const bool fresh=!held||last==riderSamples.end()||last->second!=p;
        std::vector<mod::rideseat::Found> found;bool heldDrawn=false;
        const auto placesOf=[&](uint8_t kind){std::vector<Vec> out;for(const auto& s:mod::passenger::seats(kind,config.riderPose))if(s.place)out.push_back({s.right,s.forward,s.up});return out;};
        for(const auto& v:riderVehicles()){
            if(v.owner==player)continue;
            const auto tr=rideTracks.find(v.entity);if(tr==rideTracks.end()||tr->second.empty())continue;
            const auto seats=placesOf(v.kind);heldDrawn|=held&&held->vehicle==v.entity;
            if(fresh){const auto m=tr->second.matches(seats,p);
                for(size_t k=0;k<m.size();++k)if(m[k])found.push_back({v.entity,k,*m[k]});
                // The meter of the choice itself: how near his sample comes to the path of the seat he has.
                if(held&&held->vehicle==v.entity&&held->seat<m.size()){if(m[held->seat])rideMatch.add(*m[held->seat]);else ++rideMatchMissed;}}}
        // A new sample is matched (about 20 a second); the frames between keep what it gave.
        const auto pick=fresh?seating.pick(found,heldDrawn):heldDrawn?held:std::nullopt;if(!pick)return std::nullopt;
        riderSamples[player]=p;
        in=pick->vehicle;
        for(const auto& v:riderVehicles())if(v.entity==in){const auto seats=placesOf(v.kind);if(pick->seat<seats.size())seat=seats[pick->seat];else return std::nullopt;}
    }else return std::nullopt;
    const auto tr=rideTracks.find(in);if(tr==rideTracks.end()||tr->second.empty())return std::nullopt;
    auto v=tr->second.newest();
    if(exact)*exact=mod::rideseat::place(v,seat);
    if(aheadOne)if(const auto vel=tr->second.velocity())v=mod::rideseat::ahead(v,*vel,rideFrameMs);
    return mod::rideseat::place(v,seat);}
void Runtime::othersCases(){
    auto& st=*othersState;
    if(!st.armed||!stacks||!sampler||!otherBodies||photoGuard.paused())return;
    for(auto& [key,g]:st.glides){
        const uint64_t body=otherBodies->entity(key);
        if(!body||!g.packRel||(!g.ride&&!g.mount&&g.place.empty()))continue;
        stacks->follow(key,mod::carryplace::compose(g.shown,*g.packRel));}
}
}  // namespace mod_runtime
