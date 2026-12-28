// The group story state in the mod (../world/storystate.h; docs/design/group-story-state.md): the facts this game holds
// (its orders, the announcements and early-finish questions heard, the cutscene vote, the ledger's story units, the
// rules) built into one State at the end of each story look, and the lab's puppet.storyview verbs.
#include "runtime_storystate.h"
#include <fstream>
#include <sstream>
namespace mod_runtime {
namespace ss=world::storystate;
void Runtime::publishStoryState(const mod::storycases::View& v,const mod::storycases::Settings& settings,uint64_t now){
    ss::Inputs in;in.source="mod";in.now=now;in.local=true;
    mod::earlyfinish::Finish::Picture early;bool earlyRefused=false;
    {std::lock_guard<std::mutex> guard(earlyLock);early=earlyFinish.picture(now);earlyRefused=earlyFinish.refused();}
    // This player's party: the ledger's account (a player id, as the server names him) or, before it answered, the party
    // the server put on his own events.
    in.me=!caseAccount.empty()?ss::partyOf(caseAccount):early.self?early.self:cutvoteStep.tally.self;   // the ledger's account, or the party the server put on his events, or the one it said on its answer to the vote
    if(in.me&&!config.nickname.empty())in.players.push_back({in.me,config.nickname,cutvoteGroup.host});   // his own name, even with nothing on his back
    in.rules.cases=settings.sharing?"on":"off";in.rules.finish=settings.finish;in.rules.early=settings.earlyFinish;
    in.rules.save=settings.storySave?"on":"off";in.rules.watch=cwPolicy.rule(now);in.rules.cutscene=world::cutscene::Rules[unsigned(cutvoteRule)&3];
    in.rules.cargo=!groupOrderOffTold;in.rules.readAt=storyPolicy.readAt();in.rules.known=in.rules.readAt!=0;
    in.health.serverOk=v.connected;in.health.sharing=v.sharing;in.health.loading=v.loading;
    in.health.announcementsRefused=storyCases.announcementsRefused();in.health.finishRefused=earlyRefused;
    in.hostSaving=finishHost&&finishHost->saving();
    // This game's story orders under way, from its own order table.
    for(auto& o:v.orders){
        // Result 2 is "under way" (orders.h; live sa1: order 10 read state 4 result 2), so only a completed one is left out.
        if(!mod::orders::story(o)||o.state!=mod::orders::Progress||o.result==mod::orders::Completed)continue;
        ss::Local l;l.mission=o.id;l.kind=o.detail;
        const auto text=v.texts.find(o.id);if(text!=v.texts.end()){l.number=text->second.number;l.category=text->second.category;l.name=text->second.name;}
        for(auto& u:v.units)if(u.mission==o.id&&!u.extra){++l.units;if(u.state==mod::orders::Delivered)l.delivered.insert(u.unit);}
        if(caseCore)l.collected=caseCore->withPorter(o.id);
        l.shared=storyCases.underWay().count(o.id)>0;l.destKnown=v.goals.count(o.id)>0;l.destMultiple=v.multipleGoals.count(o.id)>0;
        l.latched=storyCases.latched(o.id);l.byItself=settings.finish=="one"&&finishesItself(o.id);
        auto said=storyCases.saying().find(o.id);l.saying=said==storyCases.saying().end()?0:said->second;
        in.orders.push_back(std::move(l));
        if(in.orders.size()>=ss::OrdersMax)break;
    }
    for(auto& h:storyCases.heard(now)){
        ss::Heard heard;heard.mission=h.mission;heard.party=h.party;heard.value=h.value;heard.at=h.said;heard.own=h.own;
        in.heard.push_back(std::move(heard));
#ifdef MUTANT_STORYSTATE_ORDER_AS_PLAYER
        if(!h.orderName.empty())in.players.push_back({h.party,h.orderName,false});
#endif
        if(!h.playerName.empty())in.players.push_back({h.party,h.playerName,false});
    }
    for(auto& a:early.asks){
        ss::Ask x;x.mission=a.mission;x.party=a.own?in.me:a.party;x.nonce=a.nonce;x.units=a.units;x.at=a.started;x.name=a.name;x.own=a.own;in.asks.push_back(x);
        if(!a.name.empty())in.players.push_back({a.party,a.name,false});}
    for(auto& a:early.answers)in.votes.push_back({a.mission,a.voter?a.voter:in.me,a.nonce,a.to,a.no});
    for(auto& [m,expires]:early.permits)in.permits.push_back({m,expires});
    // The cutscene this game is in, while a group rule decides its skip.
    if(cutvoteScene.active&&cutvoteRule!=mod::cutscene::Rule::Each){
        ss::Cutscene c;c.key=int64_t(cutvoteScene.id&((uint64_t(1)<<52)-1));c.rule=in.rules.cutscene;
        const auto& t=cutvoteStep.tally;c.total=t.total;c.required=t.required;c.hostIn=t.hostIn;c.mineIn=true;c.decided=t.decided;
        c.deadline=t.leftMs>=0?now+uint64_t(t.leftMs):0;   // runs from this player's own vote only
        for(auto p:t.voters){if(!p)c.mineVoted=true;c.voters.push_back(p?p:in.me);}
        for(auto& [party,name]:t.names)in.players.push_back({party,name,party==t.host});   // who voted and who is the host, by the names they gave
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
     if(!storyReplays->storyReplay.empty()){auto d=ss::frameAt(storyReplays->storyReplay,mod::nowMs()-storyReplays->storyReplayStart).state;d.set("source","replay");return d;}
     view=storyView;}
    if(!view){ss::Inputs none;none.health.serverOk=false;none.health.sharing=false;
        auto d=ss::document(ss::build(none),mod::nowMs(),wall,0);d.set("source","none");return d;}   // no story look yet
    return ss::document(view->state,mod::nowMs(),wall,view->revision);
}
// puppet.storyview (with puppet_probe): "print 1" logs the document as one STORYSTATE line; "facts 1" logs the story fact
// resolver's read-only diagnosis and the mirror's decisions; "replay FILE" shows the frames of a JSON Lines file (relative to
// the mod's folder, or absolute) instead of the live state, from its first frame on; "live 1" ends it.
void Runtime::tickStoryView(){
    if(!config.puppetProbe||!commandWaiting(storyViewCommand))return;
    const auto text=takeCommand(storyViewCommand,"storyview");const auto stamp=mod::runStamp();
    if(mod::commands::arguments(text,"print",stamp)){note(("STORYSTATE "+storyStateDocument().dump()+"\n").c_str());return;}
    // The lab's exact fact setter (storyfacts.h parseLabSet): ONE fact of the allow-list through the game's own boolean
    // setter, read back. Refused for a name not on the list (a play fact is never mirrored), a value out of range, or a
    // fact the resolver cannot set (no object of the game's here, and not a rising boolean to raise). Acceptance
    // instrumentation only: nothing in a normal game calls it.
    if(auto args=mod::commands::arguments(text,"set",stamp)){
        if(!sfResolver){note("STORYFACTS lab set: no resolver here (the story fact mirror is off: see the STORYFACTS lines)\n");return;}
        mod::storyfacts::LabSet set;std::string why;
        if(!mod::storyfacts::parseLabSet(args->c_str(),set,why)){note(("STORYFACTS lab set refused: "+why+"\n").c_str());return;}
        const auto before=sfResolver->read(set.idx);
        const bool ok=sfResolver->set(set.idx,set.value);
        const auto after=sfResolver->read(set.idx);
        std::ostringstream o;
        o<<"STORYFACTS lab set "<<mod::storyfacts::info(set.idx).name<<" "
         <<(before.known?std::to_string(before.value):std::string("?"))<<" -> "<<set.value
         <<", reads "<<(after.known?std::to_string(after.value):std::string("?"))
         <<(ok?"":" (failed: no BooleanFact object of the game's here, and not a rising boolean to raise)")<<"\n";
        note(o.str().c_str());
        return;}
    // The resolution diagnosis: the network failure classes (missing manager/list, a wrong-typed first match), the
    // FactDatabase global-context maps, the read-only mission context and order-record evidence capture, and the
    // mirror's decisions of the known facts. Read-only: it scans memory and never sets a fact.
    if(mod::commands::arguments(text,"facts",stamp)){
        if(!sfResolver){note("STORYFACTS no resolver here (the story fact mirror is off: see the STORYFACTS lines)\n");return;}
        const bool inWorld=inWorldNow();
        const mod::orders::Table emptyOrderTable;
        const auto& orderTable=(inWorld&&sampler)?orderSnap.table(*sampler,sampler->base,mod::nowMs()):emptyOrderTable;
        const auto missionCtx=sampler?mod::storyfacts::readMissionContext(*sampler,orderTable,inWorld):mod::storyfacts::MissionContext{};
        const auto d=sfResolver->diagnose(missionCtx);
        note(("STORYFACTS diagnose "+std::string(d.category)+": "+d.detail+"\n").c_str());
        if(sampler)for(auto& l:mod::storyfacts::captureMissionEvidence(*sampler,orderTable,inWorld))note(("STORYFACTS "+l+"\n").c_str());
        for(auto& l:sfMirror.describe())note(("STORYFACTS "+l+"\n").c_str());
        return;}
    // "orders": the one live run that fixes NAME_OFF. Every order under way with its number, category and state, then
    // every LocalizedTextResource candidate on its resource: the offset (NAME_OFF), target, length, encoding and text.
    if(mod::commands::arguments(text,"orders",stamp)){
#ifdef COOP_RELEASE
        note("STORYORDER refused in a release build (lab only)\n");
#else
        if(!sampler){note("STORYORDER no game memory reader\n");return;}
        const auto all=orderSnap.orders(*sampler,sampler->base,mod::nowMs());
        std::vector<uint64_t> underWay;for(auto& o:all)if(o.state==mod::orders::Progress)underWay.push_back(o.id);
        if(underWay.empty()){note("STORYORDER no order under way\n");return;}
        for(auto& o:orderNames.read(*sampler,sampler->base,underWay)){
            std::ostringstream line;
            line<<"STORYORDER id "<<std::hex<<o.mission<<std::dec<<" no "<<o.number<<" category "<<mod::ordernames::categoryName(o.category)
                <<" state "<<o.state<<" result "<<unsigned(o.result)<<" name ";
            if(o.named)line<<(o.nameUtf16?"utf16":"utf8")<<" \""<<o.name<<"\" off 0x"<<std::hex<<o.nameOffset<<std::dec;
            else line<<"none ("<<o.why<<")";
            note((line.str()+"\n").c_str());
            std::string why;
            for(auto& c:orderNames.candidates(*sampler,sampler->base,o.mission,&why)){
                std::ostringstream cline;
                cline<<"STORYORDER candidate id "<<std::hex<<o.mission<<std::dec<<" off 0x"<<std::hex<<c.offset<<std::dec
                     <<" target 0x"<<std::hex<<c.target<<std::dec<<" len "<<c.length;
                if(c.valid)cline<<" "<<(c.utf16?"utf16":"utf8")<<" \""<<c.text<<"\"";
                else cline<<" rejected ("<<c.why<<")";
                note((cline.str()+"\n").c_str());
            }
            if(!why.empty())note(("STORYORDER candidate read: "+why+"\n").c_str());
        }
#endif
        return;
    }
    if(mod::commands::arguments(text,"live",stamp)){{std::lock_guard<std::mutex> guard(storyViewLock);storyReplays->storyReplay.clear();}note("STORYSTATE live\n");return;}
    if(auto file=mod::commands::arguments(text,"replay",stamp)){
        std::filesystem::path p(*file);if(p.is_relative())p=storyViewCommand.parent_path()/p;
        try{
            std::error_code ec;const auto size=std::filesystem::file_size(p,ec);
            if(ec||size>(uint64_t(16)<<20))throw std::runtime_error(ec?"cannot read the file":"the file is over 16 MB");
            std::ifstream f(p,std::ios::binary);std::string body((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
            auto frames=ss::frames(body);const auto n=frames.size();
            {std::lock_guard<std::mutex> guard(storyViewLock);storyReplays->storyReplay=std::move(frames);storyReplays->storyReplayStart=mod::nowMs();}
            note(("STORYSTATE replay of "+std::to_string(n)+" frame(s)\n").c_str());
        }catch(const std::exception& e){note((std::string("STORYSTATE replay refused: ")+e.what()+"\n").c_str());}
        return;}
    note("STORYSTATE command refused (print 1, facts 1, orders, replay FILE, live 1)\n");
}
}
