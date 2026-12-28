// The copies of the backpack under their load (packlook.h): on this player's own character (from his own pack, every tick), and on the
// other players' bodies (from what they sent with their gear, gearlook.h). The parts go through the game's part setter, four looks a
// second; the frame through the animate hook, whose registration holds the places of the joints and whose board their rotations.
#include "runtime.h"
#include "runtime_chargear.h"
#include "packlook.h"
#include "animpose.h"
#include <algorithm>
namespace mod_runtime {
namespace pl=mod::packlook;
struct Runtime::PackLookState {
    struct Worn {uint64_t copy=0,model=0,lookAt=0;bool in=false,told=false;mod::charfit::Frame own,held;std::optional<pl::Look> look;unsigned switched=0;std::vector<uint64_t> show;
        std::optional<pl::Harness> straps;uint64_t strapsAt=0;bool strapsIn=false;mod::charfit::Frame strapsHeld;};   // the harness on the wearer's back
    bool tried=false;mod::charlooks::PartsApi parts;uint64_t porter=0;std::map<uint64_t,Worn> worn;
};
void Runtime::tickPackLooks(uint64_t now){
    auto& st=*packLook;
    if(!sampler||!gears||photoGuard.paused())return;
    auto* hook=mod::animpose::hook();
    const auto drop=[&](PackLookState::Worn& w){if(w.in){if(hook)hook->remove(w.model);characterPoseBoard().clear(w.copy);w.in=false;}
        if(w.strapsIn){if(hook)hook->remove(w.straps->model.model);characterPoseBoard().clear(w.straps->belt);w.strapsIn=false;}
        w.straps.reset();};
    // The harness of a copy as its wearer stands or sits now (packlook.h): looked up twice a second until it is there, posed in every tick.
    const auto harness=[&](PackLookState::Worn& w){
        if(!hook||!animHookUp())return;
        if(!w.straps){
            if(now<w.strapsAt)return;
            w.strapsAt=now+500;
            const uint64_t belt=pl::childrenOf(*sampler,w.copy)[pl::Belt];uint64_t wearer=0;
            if(!belt||!sampler->read(w.copy+mod::gear::ParentOffset,&wearer,8)||!wearer)return;
            w.straps=pl::harnessOf(*sampler,belt,wearer);if(!w.straps)return;}
        const auto want=pl::harnessPose(*sampler,*w.straps);
        if(!want){if(w.strapsIn){hook->remove(w.straps->model.model);characterPoseBoard().clear(w.straps->belt);w.strapsIn=false;}
            w.straps.reset();return;}                               // the wearer has another model by now: looked up again
        const uint64_t belt=w.straps->belt;
        characterPoseBoard().publish(belt,pl::snapshot(belt,*want));
        auto places=*want;places[pl::HarnessHips].t=w.straps->own[pl::HarnessHips].t;   // the hips' place comes with the pose
        if(w.strapsIn&&!pl::moved(places,w.strapsHeld))return;
        mod::animpose::Registration r;r.entity=belt;r.model=w.straps->model.model;r.skeleton=w.straps->model.skeleton;r.joints=uint16_t(pl::HarnessJoints);
        r.rig=mod::animpose::identityRig(pl::HarnessJoints);r.latch=&places;
        if(!hook->add(r)){w.strapsIn=false;return;}
        w.strapsIn=true;w.strapsHeld=places;};
    const uint64_t porter=anchorNow().entity;
    if(porter!=st.porter){for(auto& [key,w]:st.worn)drop(w);st.worn.clear();st.porter=porter;}
    std::map<uint64_t,uint64_t> copies;
    if(porter)for(const uint64_t key:gears->keys())if(const uint64_t c=gears->copyAt(key,"HLP_Backpack"))copies[key]=c;
    for(auto it=st.worn.begin();it!=st.worn.end();){const auto c=copies.find(it->first);
        if(c!=copies.end()&&c->second==it->second.copy)++it;else{drop(it->second);it=st.worn.erase(it);}}
    if(copies.empty())return;
    if(!st.tried){st.tried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        try{st.parts=mod::charlooks::nativeParts(*sampler);}
        catch(const std::exception& e){note((std::string("PACKLOOK the cover stays as on an empty backpack: ")+e.what()+"\n").c_str());}
#endif
    }
    for(const auto& [key,copy]:copies){
        auto& w=st.worn[key];w.copy=copy;
        const bool self=key==mod::chargear::SelfGearKey,due=now>=w.lookAt;
        if(due)w.lookAt=now+250;
        harness(w);
        if(self){
            uint64_t source=0;for(const auto& c:gears->copies(key))if(c.second==copy)source=c.first;
            const auto state=source?gears->sourceState(source,porter):std::nullopt;
            if(!state||!state->second)continue;                      // the cargo menu has it: the copy stays as it is
            if(due||!w.look)w.look=pl::read(*sampler,source);
            else if(w.look->frame){pl::Body b;if(const auto f=pl::readJoints(*sampler,source,b))w.look->frame=pl::frameOf(*f);}}
        else if(due){const auto s=std::find_if(othersShown.begin(),othersShown.end(),[&](const auto& o){return o.id==key;});
            if(s!=othersShown.end()&&s->gearLooks&&s->gearLooks->pack)w.look=s->gearLooks->pack;}
        if(!w.look)continue;
        if(due&&st.parts.set)if(const auto have=pl::read(*sampler,copy)){
            const auto kids=pl::childrenOf(*sampler,copy);unsigned n=0;
            w.show.clear();for(unsigned k=0;k<pl::Children;++k)if(kids[k]&&w.look->child[k].shown&&w.look->child[k].n==have->child[k].n)w.show.push_back(kids[k]);
            for(const auto& c:pl::changes(*have,*w.look)){
                const uint64_t e=c.piece<pl::Children?kids[c.piece]:copy;
                if(!e)continue;
                if(c.part<0)gears->sourceShow(e,porter,true);else if(st.parts.set(e,unsigned(c.part),c.on))++n;}
            if(n){w.switched+=n;
                if(!w.told||w.switched-n==0){w.told=true;note(("PACKLOOK "+(self?std::string("own backpack"):"player "+std::to_string(key)+"'s backpack")+": "+std::to_string(n)+" parts as under the load"
                    +(w.look->frame?", the frame out to "+std::to_string(int(-w.look->frame->t[0][1]*100))+" cm":std::string())+"\n").c_str());}}}
        if(!w.look->frame||!hook||!animHookUp())continue;
        if(!w.in){pl::Body b;const auto own=pl::readJoints(*sampler,copy,b);if(!own)continue;w.own=*own;w.model=b.model;}
        const auto want=pl::over(w.own,*w.look->frame);
        if(!w.in||pl::moved(want,w.held)){
            pl::Body b;if(!pl::readJoints(*sampler,copy,b)||b.model!=w.model)continue;
            mod::animpose::Registration r;r.entity=copy;r.model=b.model;r.skeleton=b.skeleton;r.joints=uint16_t(pl::Joints);
            r.rig=mod::animpose::identityRig(pl::Joints);r.latch=&want;
            characterPoseBoard().publish(copy,pl::snapshot(copy,want));
            if(!hook->add(r)){w.in=false;continue;}
            w.in=true;w.held=want;}
        characterPoseBoard().publish(copy,pl::snapshot(copy,want));}
}
// Every game frame: the pieces the game has hidden again on a copy (packlook.h changes).
void Runtime::packLooksFrame(){
    auto& st=*packLook;
    if(st.worn.empty()||!sampler||!gears||photoGuard.paused()||mod::puppet::readLocalAnchor(*sampler).entity!=st.porter)return;
    for(const auto& [key,w]:st.worn)for(const uint64_t e:w.show){
        const auto s=gears->sourceState(e,st.porter);
        if(s&&!s->first)gears->sourceShow(e,st.porter,true);}}
}
