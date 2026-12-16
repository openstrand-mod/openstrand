// Gear on character bodies (chargear.h, runtime_chargear.h; docs/design/character-choice.md stage 7). Every native call
// stays in gear.h's Api (identity-checked before each call); here are only reads and the choice of body and place.
#include "runtime.h"
#include "runtime_others.h"
#include "runtime_characters.h"
#include "runtime_chargear.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdio>
namespace mod_runtime {
namespace {
CharGearState& state(Runtime& r){return r.charState->gear;}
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
        if(n.parent<0&&n.helper==helper&&(n.flags&mod::gear::FlagVisible)&&n.posed)return n;
    return std::nullopt;
}
// Where this porter's piece stands in the frame of each of its joints (nothing where a joint did not read).
std::vector<std::optional<mod::gear::Mat44>> porterLocals(Runtime& r,const mod::gear::Node& piece,size_t joints){
    std::vector<std::optional<mod::gear::Mat44>> out(joints);
    mod::gear::Node porter;if(!pose(r,state(r).world,porter))return out;
    for(size_t j=0;j<joints;++j)if(auto jm=mod::chargear::jointModel(*r.sampler,state(r).world,int(j)))out[j]=mod::chargear::measured(porter,*jm,piece);
    return out;
}
}
void charGearWearers(Runtime& r,std::vector<mod::gear::Wearer>& wearers){
    worldIs(r,r.gearPorter);
    auto& g=state(r);g.onCharacter=0;
    if(!characterGearOn(r))return;
    auto& bodies=*r.charState->bodies;
    for(auto& w:wearers){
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
                Runtime* rt=&r;const uint64_t key=w.key;
                w.places=[rt,body,key](const std::string& helper)->std::optional<mod::gear::Place>{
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
