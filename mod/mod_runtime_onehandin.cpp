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
    std::vector<mod::cargo::Record> pieces(Runtime& r,uint64_t mission,uint64_t now);
    bool byRows(Runtime& r,uint64_t mission,const std::vector<oh::Fill>& fill,std::string& why);
    std::map<uint64_t,uint64_t> household;            // of an order, as the game answers it; dropped with the world
    mod::storyfacts::Api facts;                       // set with `game`
    uint64_t place(Runtime& r,uint64_t mission,uint64_t now);
    std::optional<int64_t> limit(const mod::discovery::Sampler& s,const mod::facilitynet::Limit& l){
        return mod::storyfacts::readIntFact(s,l.guid.data(),l.least,mod::facilitynet::ResidentsContext);}
};
// The order's cases in this world that no hand-in has taken yet.
std::vector<mod::cargo::Record> Runtime::OneHandinState::pieces(Runtime& r,uint64_t mission,uint64_t now){
    std::vector<mod::cargo::Record> out;uint64_t manager=0;
    if(r.cargoManagerSlot&&r.sampler->read(r.cargoManagerSlot,&manager,8)&&manager)
        for(const auto& x:r.cargoSnap.take(*r.sampler,manager,r.cargoManagerVtable,now,0))
            if(x.mission==mission&&!(x.flags&mod::delivery::BagDelivered))out.push_back(x);
    return out;
}
// Finishes an order whose cases the group shared and this game does not all have: the open rows get what the evaluation of a
// hand-in writes (game_offsets.md, "Delivery rewards": state, the case's place in the cargo list, contents, container), then the
// terminal's own last steps (orders.h, finishOrder), then what is here of the cases goes (their count must reach zero before the
// game saves again). Refused: the rows are as they were. The rest of a delivery is the chain's (delivery.h, Job::Rows).
bool Runtime::OneHandinState::byRows(Runtime& r,uint64_t mission,const std::vector<oh::Fill>& fill,std::string& why){
#ifdef _WIN32
    constexpr size_t RowBytes=0x1c;
    struct Row { uint64_t at;std::array<uint8_t,RowBytes> was; };
    std::vector<Row> rows;
    try{
        auto calls=mod::orders::nativeFinish(*r.sampler);
        for(const auto& u:mod::orders::readUnits(*r.sampler,r.sampler->base)){
            if(u.mission!=mission||u.state!=mod::orders::NotDelivered)continue;
            const auto f=std::find_if(fill.begin(),fill.end(),[&](const oh::Fill& x){return x.unit==u.unit;});
            if(f==fill.end())continue;
            Row row{u.stateAt,{}};
            if(!r.sampler->read(u.stateAt,row.was.data(),RowBytes)){why="a cargo row is unreadable";break;}
            rows.push_back(row);
            mod::orders::markDelivered(reinterpret_cast<uint8_t*>(u.stateAt),f->life[1],f->life[0]);}
        if(why.empty()){
            const auto result=mod::orders::finishOrder(*r.sampler,r.sampler->base,{mission,true,true},calls);
            for(const auto& step:result.steps)r.note(("ONEHANDIN order "+std::to_string(mission)+" by its rows: "+step+"\n").c_str());
            if(result.done){
                if(r.cargoDelete)for(const auto& x:pieces(r,mission,mod::nowMs()))r.cargoDelete(x.index);
                return true;}
            why=result.reason;}
    }catch(const std::exception& e){why=e.what();}
    for(const auto& row:rows)std::memcpy(reinterpret_cast<void*>(row.at),row.was.data(),RowBytes);
#else
    (void)r;(void)mission;(void)fill;why="needs Windows";
#endif
    return false;
}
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
bool Runtime::finishesItself(uint64_t mission) const {return !oneHandin->failed&&!config.storyFinishMyself&&oh::quiet(mission)&&!oneHandin->core.waiting().count(mission);}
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
        if(st.game&&in.calm&&(x.running||st.core.asks(o.id))&&!st.facility.count(o.id)&&!v.multipleGoals.count(o.id)){const auto r=st.game->order(o.id);if(r.read)st.facility[o.id]=r.terminal?int32_t(r.point):-1;}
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
        std::vector<oh::UnitRow> rows;std::vector<oh::UnitCargo> here,shared;
        for(const auto& u:orderSnap.units(*sampler,sampler->base,now))if(u.mission==*step.finish&&!u.extra)rows.push_back({u.unit,u.state==mod::orders::Delivered});
        for(const auto& r:st.pieces(*this,*step.finish,now))here.push_back({r.unit,{r.life[0],r.life[1]},false});
        if(caseCore)for(const auto& c:caseCore->units())if(c.mission==*step.finish&&c.unit>=0)shared.push_back({uint8_t(c.unit),{c.life[0],c.life[1]},c.where=="delivered"});
        const auto plan=oh::planFinish(rows,here,shared);why=plan.why;
        mod::delivery::Job::Rows byRows;
        if(plan.way==oh::FinishPlan::Rows)byRows=[this,&st,mission=*step.finish,fill=plan.fill](std::string& no){return st.byRows(*this,mission,fill,no);};
        if(plan.way!=oh::FinishPlan::No&&st.chain.start(*sampler,*step.finish,now,&why,std::move(byRows)))st.running=*step.finish;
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
