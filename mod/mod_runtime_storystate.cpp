// The group story state in the mod (../world/storystate.h; docs/design/group-story-state.md): the facts this game holds
// (its orders, the announcements and early-finish questions heard, the cutscene vote, the ledger's story units, the
// rules) built into one State at the end of each story look, and the lab's puppet.storyview verbs.
#include "runtime.h"
#include <fstream>
namespace mod_runtime {
namespace ss=world::storystate;
void Runtime::publishStoryState(const mod::storycases::View& v,const mod::storycases::Settings& settings,uint64_t now){
    ss::Inputs in;in.source="mod";in.now=now;in.local=true;
    mod::earlyfinish::Finish::Picture early;bool earlyRefused=false;
    {std::lock_guard<std::mutex> guard(earlyLock);early=earlyFinish.picture(now);earlyRefused=earlyFinish.refused();}
    // This player's party: the ledger's account (a player id, as the server names him) or, before it answered, the party
    // the server put on his own events.
    in.me=caseAccount.empty()?early.self:ss::partyOf(caseAccount);
    in.rules.cases=settings.sharing?"on":"off";in.rules.finish=settings.finish;in.rules.early=settings.earlyFinish;
    in.rules.save=settings.storySave?"on":"off";in.rules.cutscene=world::cutscene::Rules[unsigned(cutvoteRule)&3];
    in.rules.cargo=!groupOrderOffTold;in.rules.readAt=storyPolicy.readAt();in.rules.known=in.rules.readAt!=0;
    in.health.serverOk=v.connected;in.health.sharing=v.sharing;in.health.loading=v.loading;
    in.health.announcementsRefused=storyCases.announcementsRefused();in.health.finishRefused=earlyRefused;
    in.hostSaving=finishHost&&finishHost->saving();
    // This game's story orders under way, from its own order table.
    for(auto& o:v.orders){
        if(!mod::orders::story(o)||o.state!=mod::orders::Progress||o.result)continue;
        ss::Local l;l.mission=o.id;l.kind=o.detail;
        for(auto& u:v.units)if(u.mission==o.id){++l.units;if(u.state==mod::orders::Delivered)l.delivered.insert(u.unit);}
        l.shared=storyCases.underWay().count(o.id)>0;l.destKnown=v.goals.count(o.id)>0;l.destMultiple=v.multipleGoals.count(o.id)>0;
        l.latched=storyCases.latched(o.id);
        auto said=storyCases.saying().find(o.id);l.saying=said==storyCases.saying().end()?0:said->second;
        in.orders.push_back(std::move(l));
        if(in.orders.size()>=ss::OrdersMax)break;
    }
    for(auto& h:storyCases.heard(now)){
        in.heard.push_back({h.mission,h.party,h.value,h.said,0,h.own});
        if(!h.name.empty())in.players.push_back({h.party,h.name,false});}
    for(auto& a:early.asks){
        ss::Ask x;x.mission=a.mission;x.party=a.own?in.me:a.party;x.nonce=a.nonce;x.units=a.units;x.at=a.started;x.name=a.name;x.own=a.own;in.asks.push_back(x);
        if(!a.name.empty())in.players.push_back({a.party,a.name,false});}
    for(auto& a:early.answers)in.votes.push_back({a.mission,a.voter?a.voter:in.me,a.nonce,a.to,a.no});
    for(auto& [m,expires]:early.permits)in.permits.push_back({m,expires});
    // The cutscene this game is in, while a group rule decides its skip.
    if(cutvoteScene.active&&cutvoteRule!=mod::cutscene::Rule::Each){
        ss::Cutscene c;c.key=int64_t(cutvoteScene.id&((uint64_t(1)<<52)-1));c.rule=in.rules.cutscene;
        const auto& t=cutvoteStep.tally;c.total=t.total;c.required=t.required;c.hostIn=t.hostIn;c.mineIn=true;
        for(auto p:t.voters){if(!p)c.mineVoted=true;c.voters.push_back(p?p:in.me);}
        in.cutscenes.push_back(c);
    }
    // The ledger's story units (case_ledger); its times are the server's seconds, made ages on this clock.
    if(caseCore){
        const int64_t wall=int64_t(v.wall);
        for(auto& c:caseCore->units()){
            ss::Unit u;u.id=c.id;u.mission=c.mission;u.unit=c.unit;u.where=c.where;u.holder=c.holder;u.holderName=c.holderName;u.by=c.by;
            if(c.changed>0&&wall>0){const int64_t age=std::max<int64_t>(0,wall-c.changed*1000);u.changed=uint64_t(age)<now?now-uint64_t(age):1;}
            if(!c.holder.empty()&&!c.holderName.empty())in.players.push_back({ss::partyOf(c.holder),c.holderName,false});
            in.units.push_back(std::move(u));}
    }
    auto snapshot=std::make_shared<StorySnapshot>();snapshot->state=ss::build(in);
    const auto key=ss::key(snapshot->state);
    std::lock_guard<std::mutex> guard(storyViewLock);
#ifndef MUTANT_STORYSTATE_FROZEN
    if(key!=storyViewKey){storyViewKey=key;++storyViewRevision;}
    snapshot->revision=storyViewRevision;storyView=std::move(snapshot);
#else
    if(!storyView){storyViewKey=key;++storyViewRevision;snapshot->revision=storyViewRevision;storyView=std::move(snapshot);}   // the first one, never again
#endif
}
json::Value Runtime::storyStateDocument(){
    const auto wall=int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    std::shared_ptr<const StorySnapshot> view;
    {std::lock_guard<std::mutex> guard(storyViewLock);
     if(!storyReplay.empty()){auto d=ss::frameAt(storyReplay,mod::nowMs()-storyReplayStart).state;d.set("source","replay");return d;}
     view=storyView;}
    if(!view){ss::Inputs none;none.health.serverOk=false;none.health.sharing=false;
        auto d=ss::document(ss::build(none),mod::nowMs(),wall,0);d.set("source","none");return d;}   // no story look yet
    return ss::document(view->state,mod::nowMs(),wall,view->revision);
}
// puppet.storyview (with puppet_probe): "print 1" logs the document as one STORYSTATE line; "replay FILE" shows the frames of a
// JSON Lines file (relative to the mod's folder, or absolute) instead of the live state, from its first frame on; "live 1" ends it.
void Runtime::tickStoryView(){
    if(!config.puppetProbe||!commandWaiting(storyViewCommand))return;
    const auto text=takeCommand(storyViewCommand,"storyview");const auto stamp=mod::runStamp();
    if(mod::commands::arguments(text,"print",stamp)){note(("STORYSTATE "+storyStateDocument().dump()+"\n").c_str());return;}
    if(mod::commands::arguments(text,"live",stamp)){{std::lock_guard<std::mutex> guard(storyViewLock);storyReplay.clear();}note("STORYSTATE live\n");return;}
    if(auto file=mod::commands::arguments(text,"replay",stamp)){
        std::filesystem::path p(*file);if(p.is_relative())p=storyViewCommand.parent_path()/p;
        try{
            std::error_code ec;const auto size=std::filesystem::file_size(p,ec);
            if(ec||size>(uint64_t(16)<<20))throw std::runtime_error(ec?"cannot read the file":"the file is over 16 MB");
            std::ifstream f(p,std::ios::binary);std::string body((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
            auto frames=ss::frames(body);const auto n=frames.size();
            {std::lock_guard<std::mutex> guard(storyViewLock);storyReplay=std::move(frames);storyReplayStart=mod::nowMs();}
            note(("STORYSTATE replay of "+std::to_string(n)+" frame(s)\n").c_str());
        }catch(const std::exception& e){note((std::string("STORYSTATE replay refused: ")+e.what()+"\n").c_str());}
        return;}
    note("STORYSTATE command refused (print 1, replay FILE, live 1)\n");
}
}
