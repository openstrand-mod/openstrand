#include "runtime.h"
#include "../data/story/native/story_catalogue.hpp"
// The story fact mirror (storyfacts.h): this game's allow-listed story facts said to the server's fact set, the group's read and counted.
namespace mod_runtime {
    void Runtime::tickStoryFacts(uint64_t now){
        namespace sf=mod::storyfacts;namespace cf=mod::cutfollow;
        if(!config.storyFacts||config.strandToken.empty()||!sampler||!config.gameThread||!dispatchVerified)return;
        const double t=double(now);
        for(auto& a:std::exchange(sfReads,{})){
            if(!a.read)continue;
            for(auto& e:a.events){auto h=sf::fromEvent(e);if(h.ok){sfMirror.hear(h,t);++sfHeard;}}}
        if(now<sfAt)return;
        sfAt=now+250;
        if(!sfTried){sfTried=true;
            sfWhy=sf::verify(*sampler);
            if(sfWhy.empty()&&!cfReader){try{cfReader=std::make_unique<cf::Reader>(*sampler);}catch(const std::exception& e){sfWhy=e.what();}}
            if(sfWhy.empty()){try{sfApi=sf::nativeApi(*sampler);}catch(const std::exception& e){sfWhy=e.what();}}
            sfOn=sfWhy.empty()&&cfReader;
            if(sfOn)sfResolver=std::make_unique<sf::Resolver>(*cfReader,*sfApi,*sampler);
            note(sfOn?(config.storyFactsApply?"STORYFACTS on: story facts are said to the group and the group's are set\n":"STORYFACTS on: story facts are said to the group and counted (the writes are off: story_facts_apply)\n")
                     :("STORYFACTS unavailable: "+sfWhy+"\n").c_str());
            if(!sfOn)health.unsupported("story_facts","story facts are not kept in step here (the game's fact code differs)",mod::nowMs());}
        if(!sfOn||!sfResolver)return;
        if(now-sfResolveAt>=1000){sfResolveAt=now;sfResolver->refresh();}
        const bool inWorld=inWorldNow();
        const mod::orders::Table emptyOrderTable;
        const auto& orderTable=inWorld?orderSnap.table(*sampler,sampler->base,now):emptyOrderTable;
        const auto missionCtx=sf::readMissionContext(*sampler,orderTable,inWorld);
        // Live check aid: how many of the allow-list's facts this game resolves in memory, and the read-only diagnosis of why
        // (missing manager/list, a wrong-typed first match, the FactDatabase maps, read-only mission context), said when the
        // number changes (at most every 10 s).
        if(sfResolver->resolved()!=sfResolvedTold&&now>=sfResolvedLogAt){sfResolvedTold=sfResolver->resolved();sfResolvedLogAt=now+10000;
            const auto d=sfResolver->diagnose(missionCtx);
            note(("STORYFACTS resolved "+std::to_string(sfResolvedTold)+" of "+std::to_string(sf::count())+" here, heard "+std::to_string(sfHeard)
                  +" from others; "+d.category+": "+d.detail+"\n").c_str());}
        if(sfWasIn&&!inWorld)sfMirror.newWorld();
        sfWasIn=inWorld;
        sf::Env env;env.enabled=config.storyFacts;env.inWorld=inWorld;env.apply=config.storyFactsApply;
        env.read=[&](int i){return sfResolver->read(i);};
        // The cutscene follow's records say which rows are followed here: a row's own facts wait while it is, for a short tail after.
        auto active=[&](int fact,bool owner){
            for(auto& [row,r]:cfFollower.records()){
                const bool live=r.state==cf::Follower::Asked||r.state==cf::Follower::Running||r.state==cf::Follower::Held;
                const bool tail=r.state==cf::Follower::Done&&t-r.doneAt<5000;
                if(!live&&!tail)continue;
                if(owner?::st::storycat::MFactOwnedBy(fact,row):(live&&::st::storycat::MFactReadBy(fact,row)))return true;}
            return false;};
        // A rising fact of a story piece this game still has to play waits (storyfacts.h, Reach).
        const auto reach=sf::reachOf(inWorld?orderSnap.orders(*sampler,sampler->base,now):std::vector<mod::orders::Order>{});
        env.ahead=[&](int i){return !sf::passed(reach,sf::storyOf(sf::info(i).name));};
        env.ownerFollowed=[&](int i){return active(i,true);};
        env.readerFollowed=[&](int i){return active(i,false);};
        env.ownerRunning=[&](int i){return active(i,true);};
        env.readerBusy=[&](int i){return active(i,false);};
        // Read-only mission context over the existing orderSnap table: classifies only verified exact order-record IDs
        // with clean state/result/instance metadata, and refuses unavailable, multi-mission, unverified, duplicate,
        // ambiguous and unknown-state cases.
        env.missionCheck=[&](int i){return missionCtx.check(i).verdict;};
        auto out=sfMirror.step(env,t);
        for(auto& l:out.log)note(("STORYFACTS "+l+"\n").c_str());
        std::vector<mod::groupevents::Event> say;
        for(auto& s:out.say)say.push_back(sf::toEvent(s.idx,s.value));
        if(!say.empty())if(auto* courier=groupCourier())courier->send(say);
        for(auto& s:out.set){
            const bool ok=sfResolver->set(s.idx,s.value);
            sfMirror.applied(s.idx,ok,t);
            note(("STORYFACTS set "+std::string(sf::info(s.idx).name)+" "+std::to_string(s.from)+" -> "+std::to_string(s.value)+(ok?"":" (failed)")+"\n").c_str());}
    }
}
