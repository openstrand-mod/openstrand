// One hand-in for the whole group (onehandin.h; docs/design/one-hand-in.md): the picture of this game's story orders and
// facilities once a second, and what the rule answers, through the terminal's own chain (delivery.h) and the facilities' setter
// (facilitynet.h). Everything the player reads goes through storyLines.
#include "runtime.h"
#include "delivery.h"
#include "facilitynet.h"
#include "onehandin.h"
#include "storyfacts.h"
namespace mod_runtime {
namespace oh=mod::onehandin;
struct Runtime::OneHandinState {
    oh::Core core;uint64_t porter=0;bool told=false,failed=false;
    std::map<uint64_t,int32_t> facility;              // an order's one delivery point: asked once per order
    std::unique_ptr<mod::delivery::Game> game;
    mod::delivery::Lab chain;std::optional<uint64_t> running;
    std::map<uint64_t,uint64_t> household;            // of an order, as the game answers it; dropped with the world
    mod::storyfacts::Api facts;                       // set with `game`
    uint64_t place(Runtime& r,uint64_t mission,uint64_t now);
    std::optional<int64_t> limit(const mod::discovery::Sampler& s,const mod::facilitynet::Limit& l){
        return mod::storyfacts::readIntFact(s,l.guid.data(),l.least,mod::facilitynet::ResidentsContext);}
};
// The household an order is for; 0: none, or not known.
uint64_t Runtime::OneHandinState::place(Runtime& r,uint64_t mission,uint64_t now){
    auto it=household.find(mission);
    if(it==household.end())try{
        const auto& table=r.orderSnap.table(*r.sampler,r.sampler->base,now,0);
        for(int32_t i=0;i<table.count;++i){
            uint64_t id=0,resource=0;
            std::memcpy(&id,table.record(i)+mod::orders::RecordId,8);std::memcpy(&resource,table.record(i),8);
            if(id==mission){it=household.emplace(mission,mod::facilitynet::nativeHousehold(*r.sampler)(resource)).first;break;}}
    }catch(const std::exception& e){r.noteLimited("onehandin-stars",60000,std::string("ONEHANDIN stars not read: ")+e.what());}
    return it==household.end()?0:it->second;
}
void Runtime::hearOneHandin(const mod::groupevents::Answer& a){if(a.read)oneHandin->core.hear(a.events);}
void Runtime::stepOneHandin(uint64_t now){   // every tick while an order is finished here
    auto& st=*oneHandin;
    if(!st.running)return;
    if(st.chain.active())st.chain.tick([this](const std::string& line){note((line+"\n").c_str());},now);
    if(st.chain.active())return;
    st.core.finished(*st.running,st.chain.ok(),now);st.running.reset();
}
void Runtime::tickOneHandin(const mod::storycases::View& v,const mod::storycases::Settings& settings,uint64_t now){
    auto& st=*oneHandin;
    const bool on=v.sharing&&settings.finish=="one";
    if(!sampler||st.failed||!config.gameThread||!dispatchVerified)return;
    const auto anchor=anchorNow();
    if(anchor.entity&&anchor.entity!=st.porter){if(st.porter)st.core.reset();st.household.clear();st.porter=anchor.entity;}   // another world
    oh::View in;in.now=now;in.on=on;in.myself=config.storyFinishMyself;in.connected=v.connected;
    in.known=!v.loading&&anchor.entity&&!v.orders.empty();
    in.calm=inWorldNow()&&!inEvent&&!v.loading&&!mod::delivery::lab().active()&&!st.running;
    if(on&&in.known&&!st.game){
        std::string why;st.game=mod::delivery::nativeGame(*sampler,&why);
        if(st.game&&why.empty())why=mod::facilitynet::verify(*sampler);
        if(st.game&&why.empty())try{st.facts=mod::storyfacts::nativeApi(*sampler);}catch(const std::exception& e){why=e.what();}
        if(!st.game||!why.empty()){st.failed=true;note(("ONEHANDIN unavailable, every player hands in their own: "+why+"\n").c_str());
            health.unsupported("story_finish","one hand-in for everyone is not available in this version of the game; every player hands in their own orders",now);return;}}
    if(on&&!st.told){st.told=true;note("ONEHANDIN on: a story order one player hands in is finished for everyone who has it\n");}
    for(const auto& o:v.orders){
        if(o.detail!=0)continue;                  // main orders
        oh::Order x;x.completed=o.result==mod::orders::Completed;x.running=!x.completed&&o.state==mod::orders::Progress;
        if(!x.running&&!x.completed)continue;
        const auto text=v.texts.find(o.id);if(text!=v.texts.end())x.name=text->second.name;
        if(st.game&&in.calm&&x.running&&!st.facility.count(o.id)&&!v.multipleGoals.count(o.id)){const auto r=st.game->order(o.id);if(r.read)st.facility[o.id]=r.terminal?int32_t(r.point):-1;}
        const auto f=st.facility.find(o.id);if(f!=st.facility.end())x.facility=f->second;
        if(on&&in.calm&&x.completed&&st.core.asks(o.id)){
            x.limit=oh::NoLimit;
            if(const uint64_t home=st.place(*this,o.id,now)){
                if(const auto s=mod::facilitynet::stars(*sampler,home))x.stars=*s;
                if(const auto l=mod::facilitynet::limitOf(*sampler,home))if(const auto have=st.limit(*sampler,*l))x.limit=int(std::clamp<int64_t>(*have,0,oh::NoLimit));}}
        if(!x.name.empty())orderTitles[o.id]=x.name;else if(const auto t=orderTitles.find(o.id);t!=orderTitles.end())x.name=t->second;
        in.orders[o.id]=std::move(x);}
    if(on&&in.calm)try{for(const auto& p:mod::facilitynet::places(*sampler))in.facilities[p.unit]={p.state,p.level};}
        catch(const std::exception& e){noteLimited("onehandin-places",60000,std::string("ONEHANDIN facilities unreadable: ")+e.what());}
    auto step=st.core.step(in);
    for(const auto& line:step.log)note((line+"\n").c_str());
    if(!step.say.empty())if(auto* courier=groupCourier())courier->send(std::move(step.say));
    for(const auto& r:step.raise)try{
        using namespace mod::facilitynet;
        Raised done;
        if(r.limit){
            const auto l=limitOf(*sampler,st.place(*this,r.mission,now));
            if(!l)continue;
            done=raiseLimit(*l,r.limit,[&](const Limit& x){return st.limit(*sampler,x);},[&](const Limit& x,int32_t v){return st.facts.setIntIn(ResidentsContext,x.fact,v);});
        }else done=r.level?raiseLevel(*sampler,r.unit,r.level,nativeLevelSetter(*sampler)):raise(*sampler,r.unit,r.state,nativeSetter(*sampler));
        const auto word=[&](uint8_t x){return r.limit?"up to "+std::to_string(x)+" stars":r.level?"level "+std::to_string(x):std::string(stateName(x));};
        note(("ONEHANDIN facility "+std::to_string(r.unit)+": "+word(done.before)+" -> "+word(done.after)+(done.why.empty()?"":" ("+done.why+")")+"\n").c_str());
    }catch(const std::exception& e){noteLimited("onehandin-raise",60000,std::string("ONEHANDIN facility not raised: ")+e.what());}
    if(step.finish){
        std::string why;
        if(st.chain.start(*sampler,*step.finish,now,&why))st.running=*step.finish;
        else{note(("ONEHANDIN order "+std::to_string(*step.finish)+" not started: "+why+"\n").c_str());st.core.finished(*step.finish,false,now);}}
    for(const auto& t:step.tell){
        const std::string who=t.by.empty()?"A friend":t.by,what=t.order.empty()?"a story order":"\""+t.order+"\"";
        std::string line;
        switch(t.line){
            case oh::Line::FinishedBy:line=who+" handed in "+what+": it is finished for you too.";break;
            case oh::Line::HandInYourself:line=who+" handed in "+what+". Go to its destination and hand it in for your own scenes.";break;
            case oh::Line::CouldNot:line=who+" handed in "+what+". Please hand it in yourself.";break;}
        note(("ONEHANDIN told: "+line+"\n").c_str());storyLines.push_back(mod::debugmenu::wide(line));}
}
}
