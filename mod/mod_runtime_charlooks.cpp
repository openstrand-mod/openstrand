// Looks on character bodies (charlooks.h, runtime_charlooks.h; docs/design/character-choice.md stage 8): this porter's
// skeleton and hood into the looks he sends; on the other players' character bodies the suit colour, the covered head items,
// the exo carriers (spawned, checked, their parts set, placed and posed as the body) and the name tag's height. Every game
// call goes through a checked Api (charbody, looks, charlooks::PartsApi, the animate hook) with the entity checked first.
#include "runtime.h"
#include "runtime_others.h"
#include "runtime_characters.h"
#include "runtime_charlooks.h"
#include "runtime_enemyanim.h"
#include "animpose.h"
#include "commands.h"
#include "gamelayout.h"
#include "gear.h"
#include <algorithm>
#include <cstdio>
#include <sstream>
namespace mod_runtime {
namespace {
using mod::charlooks::Exo;
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
bool rd(mod::discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
// The skeleton of an entity's SkinnedModel and its joint count (false: it does not read as one).
bool modelOf(mod::discovery::Sampler& s,uint64_t e,uint64_t& model,uint64_t& skeleton,int32_t& joints){
    int32_t k=0;uint64_t owner=0;model=skeleton=0;joints=0;
    return rd(s,e+mod::game::Entity::Model,model)&&model&&rd(s,model+mod::game::EntityComponent::Owner,owner)&&owner==e&&
        s.read(model+mod::game::SkinnedModel::PoseIndex,&k,4)&&k>=0&&k<=1&&rd(s,model+mod::game::SkinnedModel::skeletonOf(k),skeleton)&&skeleton&&
        s.read(skeleton+mod::game::Skeleton::JointCount,&joints,4);}
std::optional<Exo> exoNamed(const std::string& w){
    for(Exo e:{Exo::None,Exo::Power,Exo::AllTerrain,Exo::Speed,Exo::Support})if(w==mod::charlooks::exoText(e))return e;
    return std::nullopt;}
}
// ---- This porter: the skeleton and the hood he sends ----
// Lab: `looks <none|power|all-terrain|speed|support|game> <up|down|game> [porter|oxi|otter] <stamp>` stands in for what
// this porter wears (both screens follow; his own model is not changed): `game` reads the game again.
void Runtime::charLooksStamp(mod::looks::Looks& l,uint64_t porter){
    if(!config.characterLooks||!sampler)return;
    auto& st=*charLooksState;
    if(!st.readsTried){st.readsTried=true;
#ifdef _WIN32
        try{mod::charlooks::nativeChecks(*sampler);st.readsOk=true;note("CHARLOOKS skeleton and hood reads checked\n");}
        catch(const std::exception& e){note((std::string("CHARLOOKS this porter's skeleton and hood are not sent: ")+e.what()+"\n").c_str());}
#else
        st.readsOk=true;
#endif
    }
    Exo exo=Exo::None;std::optional<mod::charlooks::Hood> hood;
    if(st.readsOk){exo=st.exo.update(mod::charlooks::readPieces(*sampler,porter));hood=mod::charlooks::readHood(*sampler,porter);}
    if(st.labExo)exo=*st.labExo;
    if(st.labHood)hood=st.labHood;
    mod::charlooks::stamp(l,exo,hood);
    static const char* const types[]={"porter","oxi","sea otter"};
    std::string said=std::string("skeleton ")+mod::charlooks::exoText(exo)+", hood "+(hood?(hood->up?std::string("up (")+types[hood->type]+")":std::string("down")):std::string("unread"))
        +(st.labExo||st.labHood?" (lab)":"");
    if(said!=st.told){st.told=said;note(("CHARLOOKS this porter: "+said+"\n").c_str());}
}
// ---- The exo carriers ----
void Runtime::tickCharLooks(uint64_t now,uint64_t world,bool stopped,bool event){
    auto& st=*charLooksState;auto& cs=*charState;
    if(st.command.empty()&&!characterCommand.empty())st.command=characterCommand.parent_path()/"puppet.looks";
    if(!st.command.empty()&&commandWaiting(st.command)){
        const auto args=mod::commands::arguments(takeCommand(st.command),"looks",mod::runStamp());
        std::istringstream in(args?*args:std::string());std::string a,b,c;in>>a>>b>>c;
        const auto e=exoNamed(a);const bool hoodOk=b=="up"||b=="down"||b=="game";
        const int type=c.empty()||c=="porter"?0:c=="oxi"?1:c=="otter"?2:-1;
        if(!args||(!e&&a!="game")||!hoodOk||type<0)note("CHARLOOKS ignored malformed or foreign command (looks <none|power|all-terrain|speed|support|game> <up|down|game> [porter|oxi|otter] <stamp>)\n");
        else{
            if(a=="game")st.labExo.reset();else st.labExo=*e;
            if(b=="game")st.labHood.reset();else st.labHood=mod::charlooks::Hood{b=="up",uint8_t(type)};
            note(("CHARLOOKS lab: this porter's skeleton "+a+", hood "+b+(c.empty()?std::string():" "+c)+"\n").c_str());}}
    st.plans.clear();st.bodyOf.clear();st.idOf.clear();st.sent.clear();
    if(!config.characterLooks||!cs.bodies||!sampler||!otherBodies){
        if(st.carrierSet&&st.carrierSet->size())st.carrierSet->clear("character_looks is off or no character bodies");
        return;}
    std::map<uint64_t,const mod::others::Shown*> byId;for(const auto& s:othersShown)byId[s.id]=&s;
    std::vector<mod::charlooks::CarrierWant> wants;
    for(const auto& w:othersState->othersPlan.wants){
        const uint64_t body=charBodyOf(w.key);
        if(!body)continue;
        const uint8_t id=cs.bodies->id(w.key);
        st.bodyOf[w.key]=body;st.idOf[body]=id;
        auto s=byId.find(w.key);
        const mod::looks::Looks sent=s!=byId.end()&&s->second->outfit?*s->second->outfit:mod::looks::Looks{};
        st.sent[w.key]=sent;
        const auto plan=mod::charlooks::planFor(characters::fitFor(id),sent);
        st.plans[w.key]=plan;
        mod::charlooks::CarrierWant c;c.player=w.key;c.body=body;c.shown=cs.bodies->shownEntity(w.key)==body;
        c.exo=plan.exo;c.hood=plan.hood;c.hoodType=plan.hoodType;
        const auto pose=mod::puppet::readEntityPose(*sampler,body);
        if(pose.available&&pose.coherent)c.at=mod::puppet::transform(pose);else c.shown=false;
        wants.push_back(c);}
    bool anyWanted=false;for(const auto& c:wants)anyWanted|=c.exo!=Exo::None||c.hood;
    if(!st.carrierSet&&!st.carriersTried&&anyWanted){
        st.carriersTried=true;
        try{
            auto log=[this](const std::string& r){note(r.c_str());};
            st.spawn=std::make_shared<mod::charbody::Api>(mod::charbody::nativeApi(*sampler,[this]{return charState->porter;},log,{}));
#ifdef _WIN32
            st.parts=std::make_shared<mod::charlooks::PartsApi>(mod::charlooks::nativeParts(*sampler));
#else
            st.parts=std::make_shared<mod::charlooks::PartsApi>();
#endif
            auto b=st.spawn;auto p=st.parts;
            mod::charlooks::CarrierApi a;
            a.begin=[b](const mod::puppet::Transform& at)->uint64_t{return b->begin?b->begin(characters::sam(),at):0;};
            a.poll=[b](uint64_t t,uint64_t& e){return b->poll?b->poll(t,e):mod::entityspawn::Poll::Failed;};
            a.alive=[b](uint64_t e){return b->alive&&b->alive(e);};
            a.end=[b](uint64_t t,uint64_t e){if(b->end)b->end(t,e);};
            a.forgetWorld=[this,b]{auto& s=*charLooksState;s.posed.clear();s.carrierOf.clear();if(b->forgetWorld)b->forgetWorld();};
            a.accept=[b](uint64_t e,std::string& why){
                const mod::charbody::Facts f=b->inspect?b->inspect(e,characters::sam()):mod::charbody::Facts{};
                mod::charbody::Collision col;
                if(mod::charbody::judge(f)==mod::charbody::Refusal::Ok&&b->collisionOff)col=b->collisionOff(e);
                const auto r=mod::charbody::judge(f,col);why=mod::charbody::refusalText(r);return r==mod::charbody::Refusal::Ok;};
            a.tree=[b,p](uint64_t e)->std::optional<mod::charlooks::Tree>{if(!b->alive||!b->alive(e)||!p->tree)return std::nullopt;return p->tree(e);};
            a.setPart=[b,p](uint64_t e,unsigned part,bool on){return b->alive&&b->alive(e)&&p->set&&p->set(e,part,on);};
            a.place=[b](uint64_t e,const mod::puppet::Transform& t){if(b->place)b->place(e,t);};
            a.visible=[b](uint64_t e,bool on){if(b->visible)b->visible(e,on);};
            // In the animate hook with the body's own registration (rig, fit, latched frame): the carrier stands in the body's pose.
            a.pose=[this](uint64_t player,uint64_t e){
                auto& s=*charLooksState;auto* h=mod::animpose::hook();
                auto reg=charState->poser?charState->poser->registration(player):std::nullopt;
                uint64_t model=0,sk=0;int32_t joints=0;
                if(!h||!reg||!modelOf(*sampler,e,model,sk,joints)||joints!=int32_t(reg->joints))return false;
                const Runtime::CharLooksState::Posed key{model,reg->model,reg->fit.ratio,reg->latch!=nullptr};
                auto it=s.posed.find(e);
                if(it!=s.posed.end()&&it->second.model==key.model&&it->second.bodyModel==key.bodyModel&&it->second.ratio==key.ratio&&it->second.latched==key.latched&&h->has(model)){s.carrierOf[player]=e;return true;}
                mod::animpose::Registration r=*reg;r.entity=e;r.model=model;r.skeleton=sk;
                if(!h->add(r))return false;
                s.posed[e]=key;s.carrierOf[player]=e;return true;};
            a.unpose=[this](uint64_t e){
                auto& s=*charLooksState;bool ok=true;
                for(auto it=s.carrierOf.begin();it!=s.carrierOf.end();)if(it->second==e)it=s.carrierOf.erase(it);else ++it;
                charBoardClear(e);
                auto it=s.posed.find(e);
                if(it!=s.posed.end()){if(auto* h=mod::animpose::hook()){ok=h->remove(it->second.model);if(!ok)animState->animLeft.insert(it->second.model);}s.posed.erase(it);}
                return ok;};
            a.writes=[this](uint64_t e)->uint64_t{
                auto& s=*charLooksState;auto it=s.posed.find(e);uint64_t w=0,r=0;
                if(it!=s.posed.end())if(auto* h=mod::animpose::hook())h->bodyCounters(it->second.model,w,r);
                return w;};
            a.tinted=[this](uint64_t player,uint64_t e){
                auto& s=*charLooksState;auto it=s.sent.find(player);
                const uint8_t want=it==s.sent.end()?mod::looks::None:mod::looks::usableExos(it->second);
                if(want==mod::looks::None)return true;
                const auto* d=s.carriers.of(player);return d&&d->body()==e&&d->exos()==want;};
            st.carrierSet=std::make_unique<mod::charlooks::Carriers>(std::move(a),log);
            note("CHARLOOKS exo carriers ready\n");
        }catch(const std::exception& e){note((std::string("CHARLOOKS no exo carriers (skeletons and hoods stay off character bodies): ")+e.what()+"\n").c_str());}
    }
    if(!st.carrierSet)return;
    mod::charlooks::CarrierContext c;c.now=now;c.world=world;c.stopped=stopped;c.event=event;
    st.carrierSet->tick(c,wants);
}
uint64_t Runtime::charCarrierOf(uint64_t player){
    auto& st=*charLooksState;auto it=st.carrierOf.find(player);
    return it!=st.carrierOf.end()&&st.carrierSet&&st.carrierSet->entity(player)==it->second?it->second:0;}
// ---- Dressing: colour and tint, the covered head items ----
void Runtime::tickCharLooksDress(bool away,uint64_t now){
    auto& st=*charLooksState;
    if(!config.characterLooks||!sampler)return;
    if(!st.api&&!st.apiTried&&!st.bodyOf.empty()){st.apiTried=true;
#ifndef MOD_FAKE_NETWORK
        try{
            // Ours: a character body of this tick, or the live carrier of one of their players.
            auto ours=[this](uint64_t e){auto& s=*charLooksState;if(s.idOf.count(e))return true;
                if(s.carrierSet)for(auto& [p,b]:s.bodyOf)if(s.carrierSet->entity(p)==e)return true;
                return false;};
            st.api=std::make_unique<mod::looks::Api>(mod::looks::nativeApi(*sampler,[this]{return gearPorter;},ours));
        }catch(const std::exception& e){note((std::string("CHARLOOKS colours unavailable: ")+e.what()+"\n").c_str());}
#endif
    }
    // Covered head items: the copies of Sam's cap and glasses that hang on a body whose own mesh covers the head (or the cap
    // under the raised hood) are hidden; shown again when the cover goes (only those we hid). Each copy is checked to be a
    // child of that body before the game's visibility call.
    auto setVisible=[this](uint64_t copy,bool on){
#ifdef _WIN32
        reinterpret_cast<void(*)(uint64_t,bool)>(sampler->base+mod::charbody::SetVisibleCall)(copy,on);
#else
        (void)copy;(void)on;
#endif
    };
    std::set<uint64_t> keep;
    if(!away)for(auto& [player,body]:st.bodyOf){
        auto p=st.plans.find(player);if(p==st.plans.end())continue;
        if(!p->second.hideCap&&!p->second.hideGlasses)continue;
        const auto heads=mod::looks::headsOf(*sampler,body);
        std::vector<uint64_t> cover;
        if(p->second.hideCap&&heads.cap)cover.push_back(heads.cap);
        if(p->second.hideGlasses)for(uint64_t g:heads.glasses)if(g)cover.push_back(g);
        // A body that covers the whole head: whatever hangs on Sam's head helper goes too (its accessory tag need not be read).
        const uint64_t onHead=p->second.hideCap&&p->second.hideGlasses&&gears?gears->copyAt(player,"HLP_Head"):0;
        if(onHead&&std::find(cover.begin(),cover.end(),onHead)==cover.end())cover.push_back(onHead);
        if(st.headsTold.insert(body).second)
            note(("CHARLOOKS player "+std::to_string(player)+"'s head items on the covered body: cap "+hex(heads.cap)+", glasses "+hex(heads.glasses[0])+" "+hex(heads.glasses[1])+", on the head helper "+hex(onHead)+"\n").c_str());
        for(uint64_t copy:cover){
            uint64_t parent=0,flags=0;
            if(!rd(*sampler,copy+mod::game::Entity::Parent,parent)||parent!=body||!sampler->read(copy+mod::gear::Flags,&flags,8)){
                if(st.headsTold.insert(copy).second)note(("CHARLOOKS head item "+hex(copy)+" left: its parent "+hex(parent)+" is not the body\n").c_str());
                continue;}
            keep.insert(copy);
            if(flags&mod::gear::FlagVisible){
                setVisible(copy,false);
                const auto* row=characters::findById(st.idOf[body]);
                if(st.hidden.emplace(copy,body).second)note(("CHARLOOKS player "+std::to_string(player)+"'s head item "+hex(copy)+" hidden: "+(p->second.hood&&copy==heads.cap?std::string("under the raised hood"):std::string(row?row->key:"the body")+" covers the head")+"\n").c_str());}}}
    for(auto it=st.hidden.begin();it!=st.hidden.end();){
        if(keep.count(it->first)){++it;continue;}
        uint64_t parent=0;
        bool bodyThere=false;for(auto& [p,b]:st.bodyOf)bodyThere|=b==it->second;
        if(!away&&bodyThere&&rd(*sampler,it->first+mod::game::Entity::Parent,parent)&&parent==it->second){
            setVisible(it->first,true);
            note(("CHARLOOKS head item "+hex(it->first)+" shown again\n").c_str());}
        it=st.hidden.erase(it);}
    if(!st.api)return;
    // The bodies: the plan's colour and head items (the covered ones left out); the carriers: the sender's exos tint.
    std::vector<mod::looks::Dressers::Wearer> bodies,carriers;
    if(!away)for(auto& [player,body]:st.bodyOf){
        auto p=st.plans.find(player);if(p==st.plans.end())continue;
        mod::looks::Dressers::Wearer w;w.key=player;w.body=body;w.looks=p->second.dress;
        const bool cap=!p->second.hideCap,glasses=!p->second.hideGlasses;const uint64_t b=body;
        w.heads=[this,b,cap,glasses]{auto h=mod::looks::headsOf(*sampler,b);if(!cap)h.cap=0;if(!glasses)h.glasses[0]=h.glasses[1]=0;return h;};
        bodies.push_back(std::move(w));
        if(st.carrierSet)if(const uint64_t c=st.carrierSet->entity(player)){
            mod::looks::Dressers::Wearer t;t.key=player;t.body=c;
            mod::looks::Looks tint;auto s=st.sent.find(player);
            if(s!=st.sent.end()){tint.exos=s->second.exos;tint.porterSuit=s->second.porterSuit;}
            tint.suit=p->second.hoodSuit;   // the body's own colour (charlooks.h planFor): the raised hood matches the suit under it
            t.looks=tint;t.heads=[]{return mod::looks::Heads{};};
            carriers.push_back(std::move(t));}}
    auto log=[this](const std::string& row){note(("CHARLOOKS "+row).c_str());};
    st.bodies.tick(bodies,*st.api,now,log);
    st.carriers.tick(carriers,*st.api,now,log);
}
// ---- The name tag ----
// The tag stands on the character body whenever one is shown in place of the Sam body (whose hidden entity draws no tag),
// with character_looks on or off: the looks setting dresses the body, it does not decide whether the player is named.
uint64_t Runtime::charTagBody(uint64_t player){
    auto& st=*charLooksState;auto& cs=*charState;
    const uint64_t body=charBodyOf(player);
    if(st.tagIdOf.size()>64)st.tagIdOf.clear();   // refilled every tick for the bodies shown
    if(body&&cs.bodies)st.tagIdOf[body]=cs.bodies->id(player);
    return body;}
double Runtime::charTagLift(uint64_t body){
    auto& st=*charLooksState;
    uint8_t character=0;
    if(auto it=st.idOf.find(body);it!=st.idOf.end())character=it->second;
    else if(auto t=st.tagIdOf.find(body);t!=st.tagIdOf.end())character=t->second;
    if(!sampler||!character)return mod::charlooks::SamTag;
    auto& h=st.heads[body];
    const uint64_t now=mod::nowMs();
    // The tallest plausible head seen on this body (a crouch or a fresh, unposed body reads lower): the tag stays put.
    if(!h.at||now-h.at>=2000){h.at=now?now:1;h.height.feed(mod::charlooks::readHeadZ(*sampler,body));h.z=h.height.z();}
    const auto fit=characters::fitFor(character);
    const double lift=mod::charlooks::tagHeight(fit,h.z);
    if(!h.told&&h.z){h.told=true;char b[160];
        const auto* row=characters::findById(character);
        std::snprintf(b,sizeof b,"CHARLOOKS tag on %s: head joint at %.2f m, tag at %.2f m%s\n",row?row->key:"?",*h.z,lift,lift==mod::charlooks::SamTag+fit.tag_height_mm/1000.0?" (the column: the head reads implausible)":"");
        note(b);}
    if(st.heads.size()>64)for(auto it=st.heads.begin();it!=st.heads.end();)it=st.idOf.count(it->first)||st.tagIdOf.count(it->first)?std::next(it):st.heads.erase(it);
    return lift;}
}  // namespace mod_runtime
