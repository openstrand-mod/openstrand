// Gear on character bodies (chargear.h, runtime_chargear.h; docs/design/character-choice.md stage 7). Every native call
// stays in gear.h's Api (identity-checked before each call); here are only reads and the choice of body and place.
#include "runtime.h"
#include "runtime_others.h"
#include "runtime_characters.h"
#include "runtime_chargear.h"
#include "runtime_selfview.h"
#include "gamelayout.h"
#include "passenger.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
namespace mod_runtime {
namespace {
CharGearState& state(Runtime& r){return r.charState->gear;}
// The game's own collision switch, looked up once (chargear.h SelfUnsolid).
void solidSwitch(Runtime& r){
    auto& g=state(r);
    if(g.solidTried)return;
    g.solidTried=true;
#ifndef MOD_FAKE_NETWORK
    try{auto n=mod::passenger::nativeSolid(*r.sampler);g.solid.solid=n.solid;g.solid.set=n.set;}catch(const std::exception&){}
#endif
    if(!g.solid.set)r.note("CHARGEAR the collision switch differs in this build: what a character or another player wears stays solid\n");
}
// A new world (another porter entity): every cached model and anchor belonged to the old one's entities.
void worldIs(Runtime& r,uint64_t porter){
    auto& g=state(r);
    if(g.world==porter)return;
    g=CharGearState{};g.world=porter;
}
const mod::chargear::Model* samModel(Runtime& r){
    auto& g=state(r);
    if(!g.sam&&g.world&&r.sampler){
        g.sam=mod::chargear::readModel(*r.sampler,g.world);
        if(g.sam){r.note(("CHARGEAR this porter: "+std::to_string(g.sam->helpers.size())+" helpers, "+std::to_string(g.sam->joints.size())+" joints\n").c_str());g.samTold=false;}
        else if(!g.samTold){g.samTold=true;r.note("CHARGEAR this porter's helpers do not read: gear stays on the Sam bodies of players shown as characters\n");}
    }
    return g.sam?&*g.sam:nullptr;
}
const mod::chargear::Model* bodyModel(Runtime& r,uint64_t body){
    auto& g=state(r);
    auto it=g.models.find(body);if(it!=g.models.end())return &it->second;
    if(!r.sampler)return nullptr;
    auto m=mod::chargear::readModel(*r.sampler,body);
    if(!m){if(g.unread.insert(body).second){char b[96];std::snprintf(b,sizeof b,"CHARGEAR character body 0x%llx: its model does not read (yet)\n",(unsigned long long)body);r.note(b);}return nullptr;}
    char b[128];std::snprintf(b,sizeof b,"CHARGEAR character body 0x%llx: %zu helpers, %zu joints\n",(unsigned long long)body,m->helpers.size(),m->joints.size());r.note(b);
    return &g.models.emplace(body,std::move(*m)).first->second;
}
bool characterGearOn(Runtime& r){return r.config.characterGear&&r.charState->bodies;}
bool pose(Runtime& r,uint64_t e,mod::gear::Node& n){
    n.entity=e;n.posed=e&&r.sampler->read(e+mod::game::Entity::Position,n.position.data(),24)&&r.sampler->read(e+mod::game::Entity::Rotation,n.rotation.data(),36);
    return n.posed;
}
// This porter's own piece at `helper` (a direct child, shown), posed; nothing when it does not wear one.
std::optional<mod::gear::Node> porterPiece(Runtime& r,const std::string& helper){
    for(const auto& n:mod::gear::snapshot(*r.sampler,state(r).world))
        if(n.parent<0&&n.helper==helper&&((n.flags&mod::gear::FlagVisible)||state(r).hider.hides(n.entity))&&n.posed)return n;
    return std::nullopt;
}
// Where this porter's piece stands in the frame of each of its joints (nothing where a joint did not read).
std::vector<std::optional<mod::gear::Mat44>> porterLocals(Runtime& r,const mod::gear::Node& piece,size_t joints){
    std::vector<std::optional<mod::gear::Mat44>> out(joints);
    mod::gear::Node porter;if(!pose(r,state(r).world,porter))return out;
    for(size_t j=0;j<joints;++j)if(auto jm=mod::chargear::jointModel(*r.sampler,state(r).world,int(j)))out[j]=mod::chargear::measured(porter,*jm,piece);
    return out;
}
// Where each of Sam's pieces hangs on the character body `body` that wears `key`'s gear (one answer per helper, kept).
mod::gear::Places placesFor(Runtime& r,uint64_t body,uint64_t key){
    Runtime* rt=&r;
    return [rt,body,key](const std::string& helper)->std::optional<mod::gear::Place>{
        auto& st=state(*rt);auto& known=st.anchors[body];
        auto it=known.find(helper);
        if(it==known.end()){
            const auto* s=samModel(*rt);auto m=st.models.find(body);
            if(!s||m==st.models.end())return std::nullopt;
            auto id=st.ids.count(body)?st.ids[body]:characters::SamId;
            auto a=mod::chargear::anchorFor(helper,*s,m->second,characters::gearFitFor(id));
            // A helper this porter's model does not list (or lists on no joint we know): where this porter's own
            // piece hangs now, on its nearest joint.
            const auto* listed=s->helper(helper);
            const std::string why=listed?" (this porter's helper is on joint "+std::to_string(listed->joint)+")":" (not among this porter's helpers)";
            if(a.route==mod::chargear::Route::None)
                if(auto piece=porterPiece(*rt,helper)){
                    const auto locals=porterLocals(*rt,*piece,s->joints.size());const int j=mod::chargear::nearestJoint(locals);
                    if(j>=0)a=mod::chargear::measuredAnchor(j,*locals[size_t(j)],*s,m->second,characters::gearFitFor(id));
                }
            it=known.emplace(helper,a).first;
            if(a.route==mod::chargear::Route::None||a.route==mod::chargear::Route::Measured)rt->note(("CHARGEAR player "+std::to_string(key)+" "+helper+why+"\n").c_str());
            rt->note(("CHARGEAR player "+std::to_string(key)+" "+helper+" -> "+mod::chargear::routeText(a.route)+(a.at.empty()?std::string():" "+a.at)+"\n").c_str());
        }
        const auto& a=it->second;
        if(a.route==mod::chargear::Route::None)return std::nullopt;
        mod::gear::Place p;p.at=a.at;if(a.route==mod::chargear::Route::Joint||a.route==mod::chargear::Route::Measured)p.local=a.local;
        p.ownHelper=a.route==mod::chargear::Route::Own;p.scale=a.scale;
        return p;};
}
}
uint64_t charGearSelfBody(Runtime& r){
    return mod::chargear::selfGearBody(r.config.characterGear&&r.config.selfCharacter&&r.gears,r.selfBodyLive(),r.selfBodyOf());
}
bool charGearSelfOn(Runtime& r){return charGearSelfBody(r)!=0;}
bool charGearSelfMasked(Runtime& r){return r.config.characterGear&&r.config.selfCharacter&&(*r.selfState).masked!=0;}
bool charGearSelfReady(Runtime& r,bool could,uint64_t now){
    const uint64_t body=charGearSelfBody(r);
    if(!body||!r.sampler)return true;
    worldIs(r,r.gearPorter);
    auto& g=state(r);
    bool wanted=false,made=false;
    if(could&&!g.wait.stood(body)&&r.gearPorter){
        // What the self body will wear (charGearWearers: the porter's shown gear, without the backpack while no cases can be drawn on it)
        // and whether its copies are made (the self mirror on this body took a plan and tried every piece of it).
        wanted=!mod::chargear::selfWorn(mod::gear::worn(r.gearNodes(r.gearPorter),r.sampler->base),r.stacks!=nullptr).empty();
        const auto* m=r.gears?r.gears->of(mod::chargear::SelfGearKey):nullptr;   // no gear calls in this build: none made
        made=m&&m->body()==body&&m->planned()&&m->done();
    }
    const bool ready=g.wait.ready(body,could,wanted,made,now);
    if(g.wait.waits()!=g.waitsTold&&ready){g.waitsTold=g.wait.waits();
        r.note(("CHARGEAR own gear: the self body waited "+std::to_string(g.wait.waitedMs())+" ms for its copies before it stood in"
                +(g.wait.timeouts()?" ("+std::to_string(g.wait.timeouts())+" stood in without them after "+std::to_string(mod::chargear::SelfWait::WaitMs/1000)+" s)":std::string())+"\n").c_str());}
    return ready;
}
void charGearWearers(Runtime& r,std::vector<mod::gear::Wearer>& wearers){
    worldIs(r,r.gearPorter);
    auto& g=state(r);g.onCharacter=0;
    // The player's own gear on the self body, once the body stands in for Sam and both models read (the body's gear fit: the pick's).
    if(charGearSelfOn(r)){
        const uint64_t body=charGearSelfBody(r);
        const auto* sam=samModel(r);const auto* model=bodyModel(r,body);
        if(sam&&model){
            g.ids[body]=(*r.selfState).pick;g.keys[body]=mod::chargear::SelfGearKey;
            mod::gear::Wearer w;w.key=mod::chargear::SelfGearKey;w.body=body;w.local=true;w.places=placesFor(r,body,w.key);
            // Without the cases drawn on the copy of the backpack (no stack, no carry read) the porter's own backpack stays and carries them.
            if(!r.stacks){w.worn=mod::chargear::selfWorn(mod::gear::worn(r.gearNodes(r.gearPorter),r.sampler->base),false);}
            wearers.push_back(std::move(w));
            ++g.onCharacter;
            if(!g.selfTold){g.selfTold=true;r.note(("CHARGEAR own gear: the self body wears this porter's gear"+std::string(r.stacks?"":" (without the backpack: the cases cannot be drawn yet)")+"\n").c_str());}}}
    if(!characterGearOn(r))return;
    auto& bodies=*r.charState->bodies;
    for(auto& w:wearers){
        if(w.key==mod::chargear::SelfGearKey)continue;
        const uint64_t character=r.charBodyOf(w.key);
        const bool loading=bodies.state(w.key)==mod::charbody::State::Loading;
        uint64_t body=mod::chargear::gearBody(w.body,character,loading);
        if(body&&body==character){
            // The body's model and this porter's must both read before anything is made on it (a piece placed nowhere is
            // never tried again on that body); until then the body wears nothing.
            const auto* sam=samModel(r);const auto* model=bodyModel(r,body);
            if(!sam||!model)body=0;
            else{
                ++g.onCharacter;g.ids[body]=bodies.id(w.key);g.keys[body]=w.key;
                w.places=placesFor(r,body,w.key);
            }
        }
        w.body=body;
    }
}
uint64_t charGearBody(Runtime& r,uint64_t player,uint64_t sam){
    if(!characterGearOn(r))return sam;
    const uint64_t character=r.charBodyOf(player);
    return character?character:sam;
}
void charGearDetach(Runtime& r,uint64_t entity){
    if(!r.gears||!entity)return;
    r.gears->removeBody(entity,r.gearPorter);
    auto& g=state(r);g.models.erase(entity);g.anchors.erase(entity);g.ids.erase(entity);g.keys.erase(entity);g.unread.erase(entity);g.checked.clear();
}
bool charGearHides(Runtime& r,uint64_t entity){return state(r).hider.hides(entity);}
void charGearSelfHide(Runtime& r,bool between){
    if(!r.gears||!r.sampler)return;
    auto& g=state(r);
    const uint64_t porter=r.gearPorter;
    if(porter!=g.world)return;
    // Only while the body stands in for Sam (the copies stay on it while it latches, waits or is hidden, and Sam with his own pieces shows then).
    const bool on=charGearSelfOn(r)&&r.selfBodyOf()!=0&&(*r.selfState).porter==porter;
    // The porter's own pieces that have a copy on the self body: read from his gear as it stands now (the game replaces his pieces: a
    // source kept from the plan can be a freed one), by the helpers the copies hang for, twice every ... 100 ms.
    const uint64_t now0=mod::nowMs();
    if(!on){g.sources.clear();g.sourcesAt=0;}
    else if(!between&&now0-g.sourcesAt>=100){
        g.sourcesAt=now0;
        const auto helpers=r.gears->helpers(mod::chargear::SelfGearKey);
        const std::set<std::string> copied(helpers.begin(),helpers.end());
        g.sources=mod::chargear::ownPieces(mod::gear::plan(r.gearNodes(porter),r.sampler->base),copied,mod::gear::bootsEntity(*r.sampler,porter));}
    const std::vector<uint64_t>& sources=g.sources;
    // Only once the copies stand: a body with no copy yet keeps the porter's own gear drawing. The pieces with a copy go.
    mod::chargear::SourceHider::Api api;
    mod::gear::Mirrors* gears=r.gears.get();
    api.state=[gears,porter](uint64_t e)->std::optional<mod::chargear::SourceHider::State>{
        const auto s=gears->sourceState(e,porter);if(!s)return std::nullopt;return mod::chargear::SourceHider::State{s->first,s->second};};
    api.show=[gears,porter](uint64_t e,bool shown){gears->sourceShow(e,porter,shown);};
    const uint64_t t0=mod::nowUs();
    const size_t before=g.hider.hidden();const unsigned rehides=g.hider.rehides(),restores=g.hider.restores();
    g.hider.tick(sources,on&&!sources.empty(),api);
    // The own gear is never solid (chargear::SelfUnsolid): every piece worn on the self body, every 250 ms while it stands in.
    if(on&&!between&&mod::nowMs()-g.unsolidAt>=250){
        g.unsolidAt=mod::nowMs();
        solidSwitch(r);
        std::vector<uint64_t> pieces;
        if(const uint64_t body=charGearSelfBody(r))for(const auto& n:mod::gear::snapshot(*r.sampler,body))pieces.push_back(n.entity);
        if(g.unsolid.tick(pieces,g.solid)&&g.unsolidTold<20){++g.unsolidTold;
            r.note(("CHARGEAR own gear: "+std::to_string(g.unsolid.off())+" pieces on the self body made not solid ("+std::to_string(g.unsolid.switched())
                +" switches so far, "+std::to_string(g.unsolid.unread())+" unread): they no longer push this porter\n").c_str());}
    }
    if(on){const uint64_t d=mod::nowUs()-t0;g.hideUs+=d;g.hideMaxUs=std::max(g.hideMaxUs,d);++g.hideTicks;}
    const uint64_t now=mod::nowMs();
    // The game shows his pieces again in every frame: that alone is worth a line a minute.
    if((((g.hider.hidden()!=before||g.hider.restores()!=restores)&&now-g.selfNotedAt>=500)||(g.hider.rehides()!=rehides&&now-g.selfNotedAt>=60000))){g.selfNotedAt=now;
        r.note(("CHARGEAR own gear: "+std::to_string(g.hider.hidden())+" of the porter's own pieces hidden ("+std::to_string(sources.size())+" copies on the self body; hid "+std::to_string(g.hider.hides())+", again "+std::to_string(g.hider.rehides())+", shown again "+std::to_string(g.hider.restores())+"; hide step "+std::to_string(g.hideTicks?g.hideUs/g.hideTicks:0)+" us a tick, worst "+std::to_string(g.hideMaxUs)+" us over "+std::to_string(g.hideTicks)+" ticks)\n").c_str());}
}
void othersGearUnsolid(Runtime& r,const std::vector<uint64_t>& bodies,uint64_t now){
    auto& g=state(r);
    if(!r.sampler||now-g.othersUnsolidAt<250)return;
    g.othersUnsolidAt=now;solidSwitch(r);
    if(!g.solid.set)return;
    std::vector<uint64_t> pieces;
    for(const uint64_t body:bodies)if(body)for(const auto& n:mod::gear::snapshot(*r.sampler,body))pieces.push_back(n.entity);
    if(!g.othersUnsolid.tick(pieces,g.solid)||g.othersUnsolid.off()<=g.othersUnsolidTold)return;
    g.othersUnsolidTold=g.othersUnsolid.off();
    r.note(("CHARGEAR other players: "+std::to_string(g.othersUnsolid.off())+" worn pieces made not solid: only their bodies stop this porter\n").c_str());
}
void charGearOwnCarry(Runtime& r,const std::optional<mod::carry::Summary>& read,const std::optional<std::vector<mod::carryplace::Placed>>& placed){
    auto& g=state(r);
    g.carryItems=Runtime::backpackItems(read);g.carryKnown=read.has_value();
    if(placed){g.carryPlaced=placed;mod::chargear::keepOnBack(*g.carryPlaced);}
}
bool charGearSelfLoad(Runtime& r,mod::stack::Load& l){
    auto& g=state(r);
    l=mod::stack::Load{};l.key=mod::chargear::SelfGearKey;
    if(!charGearSelfOn(r)||!r.stacks||!r.gears)return false;
    const uint64_t pack=r.gears->copyAt(mod::chargear::SelfGearKey,"HLP_Backpack");
    const uint64_t body=charGearSelfBody(r);
    if(!pack||!body)return true;   // no copy of the backpack yet: listed, not permitted (no cases)
    uint64_t flags=0;const bool shown=r.sampler->read(body+mod::gear::Flags,&flags,8)&&(flags&mod::gear::FlagVisible);
    const auto pose=r.packPose(pack,body);
    if(!shown||!pose.available||!pose.coherent)return true;
    l.permitted=true;l.anchor=mod::puppet::transform(pose);
    // The measured load as it is; its list can be half a second behind the cases just taken or put down.
    if(!g.carryItems.empty()&&g.carryPlaced&&!g.carryPlaced->empty()){
        l.placed.emplace();
        for(const auto& p:*g.carryPlaced){if(l.items.size()>=mod::stack::Stack::MaxPlaced)break;l.items.push_back({p.item,p.variant});l.placed->push_back(p.rel);}
    }else l.items=g.carryItems;
    if(l.placed&&l.placed->size()!=l.items.size())l.placed.reset();
    return true;
}
void charGearCheck(Runtime& r,uint64_t now){
    if(!r.sampler||!r.gears||!(r.config.puppetProbe||r.config.skeletonLog))return;
    auto& g=state(r);
    if(now<g.checkAt+2000||!g.sam)return;
    g.checkAt=now;
    // Each copy on a character body against this porter's own piece it was made from: both in the frame of the same joint
    // (Sam's joint on this porter, the joint of that name on the body), the porter's fitted as the copy's anchor fits it.
    std::map<uint64_t,mod::gear::Node> own;
    for(const auto& n:mod::gear::snapshot(*r.sampler,g.world))if(n.parent<0&&n.posed)own[n.entity]=n;
    mod::gear::Node porter;if(!pose(r,g.world,porter))return;
    std::set<uint64_t> live;
    for(const auto& [body,key]:g.keys){
        auto known=g.anchors.find(body);if(known==g.anchors.end())continue;
        mod::gear::Node b;if(!pose(r,body,b))continue;
        const auto id=g.ids.count(body)?g.ids[body]:characters::SamId;
        for(const auto& [source,copy]:r.gears->copies(key)){
            auto src=own.find(source);if(src==own.end())continue;
            auto a=known->second.find(src->second.helper);
            if(a==known->second.end()||a->second.route==mod::chargear::Route::None||a->second.samJoint<0)continue;
            const auto pj=mod::chargear::jointModel(*r.sampler,g.world,a->second.samJoint),bj=mod::chargear::jointModel(*r.sampler,body,a->second.joint);
            mod::gear::Node c;if(!pj||!bj||!pose(r,copy,c))continue;
            const auto mine=mod::chargear::measured(porter,*pj,src->second),theirs=mod::chargear::measured(b,*bj,c);
            if(!mine||!theirs)continue;
            const auto expected=mod::chargear::fitted(*mine,characters::gearFitFor(id));
            live.insert(copy);
            const double off=mod::chargear::offMm(expected,*theirs);
            auto& seen=g.checked[copy];
            // Said once, then when it moved by 10 mm or more (a walking body's copies are read a frame apart from its joints).
            if(seen.n&&std::fabs(off-seen.off)<10)continue;
            seen.off=off;++seen.n;
            char line[320];
            std::snprintf(line,sizeof line,"GEARFIT player %llu %s on %s (%s): this porter's %d,%d,%d mm, the copy %d,%d,%d mm, off %.0f mm\n",(unsigned long long)key,
                src->second.helper.c_str(),a->second.at.c_str(),mod::chargear::routeText(a->second.route),
                int(std::lround(expected[12]*1000)),int(std::lround(expected[13]*1000)),int(std::lround(expected[14]*1000)),
                int(std::lround((*theirs)[12]*1000)),int(std::lround((*theirs)[13]*1000)),int(std::lround((*theirs)[14]*1000)),off);
            r.note(line);
        }
    }
    for(auto it=g.checked.begin();it!=g.checked.end();)if(live.count(it->first))++it;else it=g.checked.erase(it);
}
}  // namespace mod_runtime
