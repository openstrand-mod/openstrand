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
                ++g.onCharacter;g.ids[body]=bodies.id(w.key);
                Runtime* rt=&r;const uint64_t key=w.key;
                w.places=[rt,body,key](const std::string& helper)->std::optional<mod::gear::Place>{
                    auto& st=state(*rt);auto& known=st.anchors[body];
                    auto it=known.find(helper);
                    if(it==known.end()){
                        const auto* s=samModel(*rt);auto m=st.models.find(body);
                        if(!s||m==st.models.end())return std::nullopt;
                        auto id=st.ids.count(body)?st.ids[body]:characters::SamId;
                        it=known.emplace(helper,mod::chargear::anchorFor(helper,*s,m->second,characters::gearFitFor(id))).first;
                        const auto& a=it->second;
                        rt->note(("CHARGEAR player "+std::to_string(key)+" "+helper+" -> "+mod::chargear::routeText(a.route)+(a.at.empty()?std::string():" "+a.at)+"\n").c_str());
                    }
                    const auto& a=it->second;
                    if(a.route==mod::chargear::Route::None)return std::nullopt;
                    mod::gear::Place p;p.at=a.at;if(a.route==mod::chargear::Route::Joint)p.local=a.local;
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
    auto& g=state(r);g.models.erase(entity);g.anchors.erase(entity);g.ids.erase(entity);g.unread.erase(entity);g.checked.clear();
}
void charGearCheck(Runtime& r,uint64_t now){
    if(!r.sampler||!r.gears||!(r.config.puppetProbe||r.config.skeletonLog))return;
    auto& g=state(r);
    if(now<g.checkAt+2000)return;
    g.checkAt=now;
    std::set<uint64_t> live;
    auto pose=[&](uint64_t e,mod::gear::Node& n){
        n.entity=e;n.posed=r.sampler->read(e+mod::game::Entity::Position,n.position.data(),24)&&r.sampler->read(e+mod::game::Entity::Rotation,n.rotation.data(),36);
        return n.posed;};
    for(auto& [body,known]:g.anchors){
        mod::gear::Node b;if(!pose(body,b))continue;
        for(const auto& n:mod::gear::snapshot(*r.sampler,body)){
            if(n.parent>=0||n.helper.empty())continue;
            for(const auto& [helper,a]:known){
                if(a.route==mod::chargear::Route::None||a.at!=n.helper)continue;
                const auto jm=mod::chargear::jointModel(*r.sampler,body,a.joint);
                mod::gear::Node c;if(!jm||!pose(n.entity,c))break;
                const auto m=mod::chargear::measured(b,*jm,c);if(!m)break;
                mod::gear::Mat44 expected=mod::chargear::identity();
                if(a.route==mod::chargear::Route::Joint)expected=a.local;
                else if(auto it=g.models.find(body);it!=g.models.end())if(const auto* h=it->second.helper(helper))expected=h->matrix;
                live.insert(n.entity);
                char line[320];
                std::snprintf(line,sizeof line,"GEARFIT %s on %s (%s): expected %d,%d,%d mm, measured %d,%d,%d mm, off %.0f mm (from the inverse %.0f mm)\n",helper.c_str(),a.at.c_str(),mod::chargear::routeText(a.route),
                    int(std::lround(expected[12]*1000)),int(std::lround(expected[13]*1000)),int(std::lround(expected[14]*1000)),
                    int(std::lround((*m)[12]*1000)),int(std::lround((*m)[13]*1000)),int(std::lround((*m)[14]*1000)),mod::chargear::offMm(expected,*m),
                    mod::chargear::offMm(mod::chargear::rigidInverse(expected),*m));
                auto& seen=g.checked[n.entity];const double off=mod::chargear::offMm(expected,*m);
                // Said the first three times, then when the offset moved by 10 mm or more (a walking body's copies are read a
                // frame apart from its joints).
                if(seen.n<3||std::fabs(off-seen.off)>=10){r.note(line);seen.off=off;++seen.n;}
                break;
            }
        }
    }
    for(auto it=g.checked.begin();it!=g.checked.end();)if(live.count(it->first))++it;else it=g.checked.erase(it);
}
}  // namespace mod_runtime
