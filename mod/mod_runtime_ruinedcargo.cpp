// A ruined package of a main order does not end the order, and a terminal gives a new one (ruinedcargo.h,
// docs/reference/features/ruined-cargo.md). The hooks go in with the game's memory; every second the main orders under way are
// published for them. When a terminal's menu opens, before it lists what can be handed in, the ruined cases become new ones.
#include "runtime.h"
#include "runtime_headers.h"
#include "gamelayout.h"
#include "itemnames.h"
#include "ruinedcargo.h"
#include <cmath>
namespace mod_runtime {
namespace {
namespace rc=mod::ruinedcargo;
constexpr uint64_t OrdersEveryMs=1000;
}
struct Runtime::RuinedCargoState {
    bool tried=false,open=false;uint64_t ordersAt=0,told=0,given=0;std::set<uint64_t> mains;rc::Desk desk;mod::itemnames::Reader items;
};
void Runtime::tickRuinedCargo(uint64_t now){
    if(!config.replaceRuinedCargo||!sampler||!cargoManagerSlot)return;
    auto& st=*ruinedCargo;
    if(!st.tried){st.tried=true;
#ifndef MOD_FAKE_NETWORK
        try{rc::install(*sampler);note("RUINED a ruined package of a main order no longer ends the order\n");}
        catch(const std::exception& e){note((std::string("RUINED unavailable: ")+e.what()+"\n").c_str());
            health.unavailable("replace_ruined_cargo","a ruined package of a main order still ends the order: this game's cargo routine differs",mod::nowMs());}
#endif
    }
    if(!rc::installed())return;
    const auto may=rc::moment(inWorldNow(),cache.available,terminalNow,gameStateNow);
    if(!may.arm)rc::arm(false);   // a load, a scene: what the game takes out of the world is no loss
    if(!may.arm&&!may.desk){st.ordersAt=0;st.desk.step(false,{},{},{},{},{});return;}
    if(now>=st.ordersAt+OrdersEveryMs||!st.ordersAt){st.ordersAt=now;
        std::set<uint64_t> mains;for(auto& o:orderSnap.orders(*sampler,sampler->base,now))if(o.state==mod::orders::Progress&&o.result!=mod::orders::Completed&&o.detail==0)mains.insert(o.id);
        if(mains!=st.mains){st.mains=mains;rc::mains().set(mains);}
        if(may.arm)rc::arm(true);}
    uint64_t manager=0;
    auto records=[&](uint64_t age)->const std::vector<mod::cargo::Record>*{
        if(!manager&&(!sampler->read(cargoManagerSlot,&manager,8)||!manager))return nullptr;
        return &cargoSnap.take(*sampler,manager,cargoManagerVtable,now,age);};
    auto named=[&](uint32_t hash,double amount){
        auto name=st.items.name(*sampler,sampler->base,hash,amount,now);
        if(!name.empty())return name;
        // An order's cargo has names of its own, on the order's resource.
        for(auto& o:orderNames.read(*sampler,sampler->base,std::vector<uint64_t>(st.mains.begin(),st.mains.end())))if(o.found)st.items.order(*sampler,sampler->base,o.address);
        return st.items.name(*sampler,sampler->base,hash,amount,now);};
    // Several at once (a fall with the whole load): one line. The game names each package itself.
    unsigned said=0;
    for(auto& e:rc::drain()){++st.told;
        note(("RUINED order "+std::to_string(e.mission)+" unit "+std::to_string(unsigned(e.unit))+(e.destroyed?" (destroyed where it lay)":"")+": the order goes on\n").c_str());
        if(!said++)storyLines.push_back(unicode::units(rc::ruinedLine()));}
    if(!may.desk){st.open=false;st.desk.step(false,{},{},{},{},{});return;}
    if(!st.desk.due(true))return;
    const auto* all=records(0);if(!all)return;
    if(!st.open){st.open=true;size_t cases=0,ruined=0;for(auto& r:*all)if(r.mission&&st.mains.count(r.mission)){++cases;ruined+=!(r.life[1]>0);}
        if(ruined)note(("RUINED a terminal opens: "+std::to_string(st.mains.size())+" main orders, "+std::to_string(cases)+" of their packages here, "+std::to_string(ruined)+" ruined\n").c_str());}
    const auto& p=cache.local.position;
    const auto give=st.desk.step(true,*all,st.mains,{p[0],p[2],p[1]},
        [this](uint64_t slot){return caseCore&&caseCore->mirror(slot);},
        [this](const mod::cargo::Record& r)->std::optional<rc::Wear>{
            uint32_t contents=0,box=0;if(!r.def||!sampler->read(r.def+mod::game::DSGameBaggageListItem::DurabilityOfContents,&contents,4)||!sampler->read(r.def+mod::game::DSGameBaggageListItem::DurabilityOfCase,&box,4))return {};
            return rc::Wear{float(box),float(contents)};});
    said=0;
    for(auto& g:give){
        const auto floor=g.bring?layPlace({p[0],p[2],p[1]},said+1):std::nullopt;   // free floor around him (the first place is his own), clear of the terminal's own lift
        const bool ok=writeCargo(g.index,g.slot,mod::game::DSBaggage2::Life,g.life),brought=ok&&g.bring&&moveCargo(g.index,g.slot,floor?*floor:g.at);
        note(("RUINED record "+std::to_string(g.index)+(ok?" is a new package":" could not be written")+(g.bring?brought?", brought to the terminal":", could not be brought":"")+"\n").c_str());
        if(!ok)continue;
        ++st.given;if(++said<=3)storyLines.push_back(unicode::units(rc::newLine(named(g.name,g.amount),brought)));}
}
}
