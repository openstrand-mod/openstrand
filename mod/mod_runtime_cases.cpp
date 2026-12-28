// The case ledger on the game thread (caseledger.h, casecourier.h; docs/design/case-ledger.md). The core compares the
// game's cargo records with the server's ledger; this file feeds it the records and the answers, sends its requests through
// the courier, and does its actions with the game's cargo calls. Axes: the core and the server use the wire's (x, y up, z);
// the records and the game's calls use the game's (z up): swapped on the way in and out.
#include "../common/utf8.h"
#include "runtime.h"
#include "runtime_cases.h"
#include "gamelayout.h"
#include "../core/api.h"
#include "../common/fileio.h"
#include "pickuptarget.h"
#include "worldgen.h"
#include "worldpost.h"
#include "worldlab.h"
#include "codepins.h"
#include "worldcargo.h"
#include <chrono>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    namespace {
        std::array<double,3> swapAxes(const std::array<double,3>& a){return {a[0],a[2],a[1]};}
        const char* kindName(mod::caseledger::Action::Kind k){
            using K=mod::caseledger::Action;
            switch(k){case K::Create:return "create";case K::AddToPorter:return "add";case K::Delete:return "delete";case K::Move:return "move";case K::SetLife:return "setlife";case K::SetAmount:return "setamount";case K::Veto:return "veto";case K::Arrive:return "arrive";case K::Tag:return "tag";case K::ReplaceMule:return "replace-mule";case K::IntoPost:return "into-post";}
            return "?";}
        constexpr uint64_t AddWaitMs=8000;
        constexpr uint64_t EndedEveryMs=2000;
        // What a request asked and where this porter stood when it went (the ledger's axes, as the request's own place): said with a refusal.
        std::string caseAsked(const mod::caseledger::Request& q,const std::array<double,3>& porter){
            char b[96];std::snprintf(b,sizeof b,"; porter at %.1f,%.1f,%.1f",porter[0],porter[1],porter[2]);
            return mod::caseledger::describe(q)+b;}
    }
    void Runtime::worldCargoStart(){
        if(!config.caseLedger||!config.shareWorldCargo||config.onlineServer.empty()||config.strandToken.empty())return;
        cases->worldCargoScope=mod::worldcargo::scope(config.onlineServer,config.strandToken);cases->worldCargoCache=modFolder/("world-cargo-"+cases->worldCargoScope+".json");
        try{safePath(cases->worldCargoCache);std::ifstream f(cases->worldCargoCache);if(f){std::string text((std::istreambuf_iterator<char>(f)),{});if(!mod::worldcargo::decode(text,cases->worldCargoScope,cases->worldCargoSet))note("WCARGO cache unreadable; awaiting server feed\n");}}
        catch(const std::exception& e){note((std::string("WCARGO cache unavailable: ")+e.what()+"\n").c_str());}
        mod::worldcargo::set(true,cases->worldCargoSet);
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(sampler)try{mod::worldcargo::install(*sampler);cases->worldCargoVetoUp=true;note("WCARGO creation veto installed before world load\n");}catch(const std::exception& e){note((std::string("WCARGO creation veto unavailable: ")+e.what()+"; census reconciliation remains on\n").c_str());
            health.unavailable("world_cargo_veto","cannot stop the game making its own copy of shared lost cargo here; extra copies are removed afterwards instead",mod::nowMs());}
#endif
    }
    void Runtime::worldCargoSave(){
        if(cases->worldCargoCache.empty())return;
        try{safePath(cases->worldCargoCache);auto temp=cases->worldCargoCache;temp.concat(".tmp");safePath(temp);   // the file replaceFile writes first
            common::replaceFileOrThrow(cases->worldCargoCache,mod::worldcargo::encode(cases->worldCargoScope,cases->worldCargoSet));
        }catch(const std::exception& e){noteLimited("wcache",60000,std::string("WCARGO cache unavailable: ")+e.what());}
    }
    // The cases he ended himself, kept beside the mod: a save of before has them again (caseledger.h Core::ended).
    void Runtime::endedStart(){
        cases->endedFile=modFolder/"cases-ended.json";
        try{safePath(cases->endedFile);std::ifstream f(cases->endedFile,std::ios::binary);if(!f)return;
            const std::string text((std::istreambuf_iterator<char>(f)),{});caseCore->ended(mod::caseledger::endedFrom(text));}
        catch(const std::exception& e){note((std::string("CASES the cases ended before cannot be read: ")+e.what()+"\n").c_str());}}
    void Runtime::endedSave(){
        if(!caseCore||cases->endedFile.empty()||caseCore->endedVersion()==cases->endedKept)return;
        try{safePath(cases->endedFile);auto temp=cases->endedFile;temp.concat(".tmp");safePath(temp);
            common::replaceFileOrThrow(cases->endedFile,mod::caseledger::endedDocument(caseCore->ended()));cases->endedKept=caseCore->endedVersion();}
        catch(const std::exception& e){noteLimited("ended",60000,std::string("CASES the cases ended here cannot be kept: ")+e.what());}}
    bool Runtime::caseLog(const std::string& kind,uint64_t now,uint64_t everyMs){
        auto& at=cases->caseLogAt[kind];if(at&&now-at<everyMs)return false;at=now;return true;}
    // An action on the same case that keeps coming back (live 2026-12-02: a case's condition was rewritten every 5 s) is the sign of two sides
    // disagreeing. Counted per case and kind over 60 s windows: said when it reaches 5, and the window's total when it ends with more.
    void Runtime::caseRepeated(const char* what,const std::string& id,uint64_t now){
        constexpr uint64_t WindowMs=60000;constexpr unsigned Threshold=5;
        auto& r=cases->caseRepeats[std::string(what)+" "+id];
        if(!r.start||now-r.start>=WindowMs){
            if(r.count>Threshold)note(("CASES "+id+" "+what+" "+std::to_string(r.count)+" times in "+std::to_string((now-r.start)/1000)+" s\n").c_str());
            r=CaseState::CaseRepeat{now,0,false};
            if(cases->caseRepeats.size()>512)for(auto it=cases->caseRepeats.begin();it!=cases->caseRepeats.end();)if(it->second.count<Threshold&&now-it->second.start>=WindowMs)it=cases->caseRepeats.erase(it);else ++it;}
        if(++r.count==Threshold&&!r.told){r.told=true;
            note(("CASES "+id+" "+what+" "+std::to_string(r.count)+" times in "+std::to_string((now-r.start)/1000)+" s (repeating: the game and the ledger keep disagreeing about this case)\n").c_str());}
    }
    void Runtime::noteLimited(const std::string& key,uint64_t everyMs,const std::string& text){
        {std::lock_guard<std::mutex> guard(noteLimitedLock);const uint64_t now=mod::nowMs();auto& at=noteLimitedAt[key];if(at&&now-at<everyMs)return;at=now;}
        note((text+"\n").c_str());}
    // A cargo record into the slot of that kind of one of `points` (a MULE post, a facility's locker) with the game's own calls; "" when it is in.
    std::string Runtime::intoHolder(uint32_t index,uint64_t handle,uint32_t construction,uint8_t kind,const std::vector<mod::worldpost::Point>& points){
#ifdef _WIN32
        if(!mod::worldcargo::carrierCallsDiffer(*sampler).empty())return "the game's carrier calls differ from the pinned image";
        const mod::worldpost::Point* at=nullptr;for(auto& p:points)if(p.construction==construction)at=&p;
        if(!at)return "it does not stand here";
        uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return "the cargo manager is not readable";
        const mod::ImageBase base=sampler->base;mod::worldpost::Calls calls;
        calls.remove=[base](uint64_t c,uint64_t record,uint8_t k){reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(base+mod::worldcargo::CarrierRemoveRva)(c,record,k,1,0);};
        calls.add=[base](uint64_t c,uint8_t k,uint64_t record){return reinterpret_cast<uint8_t(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(base+mod::worldcargo::CarrierAddRva)(c,k,record,1,1)!=0;};
        return mod::worldpost::place(*sampler,manager,index,handle,*at,kind,calls);
#else
        (void)index;(void)handle;(void)construction;(void)kind;(void)points;return "the carrier calls need the game";
#endif
    }
    // Which records the lost-cargo generators made (worldgen.h): marked with the generator and its seed for the core, and the history of
    // those records written as WCARGO lines for the live check (what a pick-up does to the generator's node, whether and when it makes
    // the item again).
    void Runtime::worldCargoMark(std::vector<mod::cargo::Record>& records,bool full){
        const auto mules=mod::mulecargo::read(*sampler,censusNow().mules(*sampler));
        const auto runsHere=[this](const mod::enemies::Mule& m){
            const auto key=mod::worldmules::worldKey(m.uuid);const auto* owner=trapAuth.find(key);
            return !owner||owner->player==config.playerId;};
        cases->muleCargoTracker.annotate(records,mules,runsHere);
        cases->mulesRun.clear();
        for(auto& m:mules)if(runsHere(m.actor)&&mod::enemies::condition(m.actor.state,m.actor.flags)==mod::enemies::Up)
            cases->mulesRun.push_back({mod::mulecargo::uuid(m.actor.uuid),m.actor.position,trapAuth.find(mod::worldmules::worldKey(m.actor.uuid))!=nullptr});
        // The MULE posts here: a MULE delivers into the private slot (19, live ms3), the one named for a case taken home.
        if(const uint64_t now=mod::nowMs();!cases->mulePostsAt||now-cases->mulePostsAt>=10000){cases->mulePostsAt=now;cases->mulePosts.clear();
            cases->mulePostPoints=mod::worldpost::points(*sampler);
            for(auto& p:cases->mulePostPoints)cases->mulePosts.push_back({"post-"+std::to_string(p.construction)+"-"+std::to_string(unsigned(mod::worldpost::SlotPrivate)),p.at});}
        // A record in a MULE post is named by the post's construction and slot, not its local carrier id (worldpost.h).
        // This is needed for stolen ledger cases whatever `share_world_cargo` says, so it runs before the gate.
        {std::string why;mod::worldpost::annotate(*sampler,records,&why);
         if(!why.empty()){noteLimited("postread",60000,"WCARGO posts unavailable: "+why+" (a shelf case says `locker` for its carrier)\n");
             health.unavailable("mule_cargo","cannot read the MULE posts here, so a case on a MULE's shelf is shown as being in a locker; cases still reach you when you take them",mod::nowMs());}
         else health.available("mule_cargo",mod::nowMs());}
        if(!config.shareWorldCargo)return; // MULE identities above are also needed for stolen ledger cases.
        std::string why;auto origins=mod::worldgen::read(*sampler,&why);
        if(origins.empty()&&!why.empty()){if(!cases->worldGenNoted){cases->worldGenNoted=true;note(("WCARGO generators unavailable: "+why+" (generated lost cargo stays per game)\n").c_str());}
            health.unavailable("share_world_cargo","cannot read the game's lost cargo spots, so lost cargo made in the open world stays per game; story cases are shared as usual",mod::nowMs());return;}
        health.available("share_world_cargo",mod::nowMs());
        mod::worldgen::annotate(records,origins);
        for(auto& line:cases->worldWatch.update(records,origins,full))note((line+"\n").c_str());
    }
    // The health table's asked-for states and "now" texts for the story and cargo features (modstatus.h). The refusals and the
    // failures are reported at their own sites; this says what is asked for and what each is doing, once a second.
    void Runtime::tickHealth(uint64_t now){
        if(now<cases->healthAt+1000)return;cases->healthAt=now;
        health.ask("case_ledger",config.caseLedger,now);
        health.ask("order_cargo",config.caseLedger,now);
        health.ask("case_markers",config.caseMarkers,now);
        health.ask("story_panel",config.storyPanel,now);
        health.ask("status_screen",config.statusScreen,now);
        health.ask("share_world_cargo",config.shareWorldCargo,now);
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        health.ask("world_cargo_veto",config.shareWorldCargo,now);   // the veto is only installed in the real game
#else
        health.ask("world_cargo_veto",false,now);
#endif
        health.ask("mule_cargo",config.caseLedger,now);
        // The rest of the features players use in group play: asked for by the config; their refusals are reported at their sites.
        {const std::pair<const char*,bool> asked[]={
            {"online_server",!config.onlineServer.empty()},{"login_ticket_guard",config.loginTicketGuard},{"server_world",!config.serverWorld.empty()},{"offer_strand",config.offerStrand},
            {"group_roster",config.groupRoster},{"gestures",config.gestures},{"group_pings",config.groupPings},{"group_signals",config.groupSignals},{"group_shout",config.groupShout},
            {"group_rescue",config.groupRescue},{"group_pull_free",config.groupPullFree},{"group_carry",config.groupCarry},{"group_scan",config.groupScan},{"spectate",config.spectate},
            {"others_bodies",config.others>0},{"others_gear",config.others>0},{"auto_continue",config.autoContinue},{"own_look",config.keepOwnLook&&!config.onlineServer.empty()},{"partner_tag",config.partnerTag},{"chat",config.chat},{"travel",config.travel},{"player_map",config.playerMap},{"player_hud",config.playerHud},{"group_markers",config.groupMarkers},
            {"group_handover",config.groupHandover},{"group_load",config.groupLoad},{"parked_vehicles",config.parkedVehicles},{"others_vehicles",config.othersVehicles},{"vehicle_push",config.vehiclePush},{"vehicle_drive_apply",config.vehicleDriveApply},
            {"rider_pose",config.riderPose},{"others_carts",config.othersCarts},{"build_received",config.buildReceived},{"build_social",config.buildSocial},{"group_materials",config.groupMaterials},
            {"group_signs",config.groupSigns},{"group_ziplines",config.groupZiplines},{"group_roads",config.groupRoads},{"group_footpaths",config.groupFootpaths},{"group_wear",config.groupWear},
            {"group_voidouts",config.groupVoidouts},{"group_orders",config.groupOrders},{"group_replays",config.groupReplays},
            {"story_lead",config.orderGateApply&&storyLeadOne},{"cutscene_skip",config.cutsceneSkip!="each"},{"story_dialogs",config.storyDialogs},{"group_bosses",config.groupBosses},
            {"host_fights",config.hostFights||config.joinFights},{"group_gazer_authority",config.groupGazerAuthority},{"group_bt_hunts",config.groupBtHunts},{"catch_feed",config.catchFeed}};
         for(auto& a:asked)health.ask(a.first,a.second,now);}
        health.waiting("case_ledger",config.caseLedger&&!caseCore?"waiting for the server":"",now);
        health.waiting("world_cargo_veto",config.shareWorldCargo&&!cases->worldCargoVetoUp?"waiting for the server":"",now);
        health.waiting("story_panel",config.storyPanel&&!storyPanelUp&&storyPanelWhy.empty()?"waiting for the game world":"",now);
        health.waiting("share_world_cargo",config.shareWorldCargo&&caseCore&&!cases->worldCargoOn?"this server does not share lost cargo":"",now);
        if(caseCore)health.nowText("case_ledger",std::to_string(caseCore->mapped())+" cases shared");
        health.nowText("order_cargo",orderStrip.blockedCount()?std::to_string(orderStrip.blockedCount())+(orderStrip.blockedCount()==1?" order":" orders")+" left alone: deleting its duplicate cases broke it":orderCaseCreate?"ready":"ready when a friend drops a case");
        health.nowText("case_markers",std::to_string(caseMarksNow.size())+(caseMarksNow.size()==1?" case marked, ":" cases marked, ")+std::to_string(casePinsNow.size())+(casePinsNow.size()==1?" map pin":" map pins"));
        health.nowText("story_panel",storyPanelUp?"strip, group panel and cards on":"");
        health.nowText("status_screen",config.statusKey?"open with "+mod::modstatus::keyLabel(config.statusKey):"no key");
        health.waiting("status_screen",config.statusScreen&&!storyPanelUp&&storyPanelWhy.empty()?"waiting for the game world":"",now);
        // The one-time notice (modstatus.h): a feature that stops working says so once through the game's own notice line.
        health.setKeyName(mod::modstatus::keyLabel(config.statusKey));
        for(auto& n:health.takeNotices())if(config.statusScreen)storyLines.push_back(mod::debugmenu::wide(n));
        health.nowText("share_world_cargo",cases->worldCargoSet.empty()?"no lost cargo known yet":std::to_string(cases->worldCargoSet.size())+" lost cargo shared");
        health.nowText("mule_cargo","MULE loot kept the same for the group");
    }
    void Runtime::tickServerFailures(uint64_t now){
        if(now<serverFailuresAt+5000)return;serverFailuresAt=now;
        for(auto& line:mod::strand::takeFailures(60000))note((line+"\n").c_str());}
    // The poke. A 200 answer to a request that changes a case (every op but the hello and the condition batch) marks one
    // pending; tickCasePoke sends it, at most one in CasePokeEveryMs. A refused or failed request changed nothing.
    void Runtime::casePokeWanted(mod::caseledger::Op op){
        using mod::caseledger::Op;
        switch(op){case Op::Reserve:case Op::Release:case Op::Take:case Op::Put:case Op::Give:case Op::Deliver:case Op::Lose:case Op::Gone:case Op::Make:case Op::Fix:cases->casePokePending=true;break;default:break;}
    }
    void Runtime::tickCasePoke(uint64_t now){
        if(!caseCourier)return;
        // From another player: the ledger changed near him; read the feed now. The signal carries nothing else.
        for(auto& n:takeGroupSignals(SignalQueue::Cases)){
            (void)n;++casePokesGot;
            if(caseLog("pokeheard",now,10000))note(("CASES poke heard ("+std::to_string(casePokesGot)+" so far): the feed is read now\n").c_str());
#ifndef MOD_MUTANT_CASES_POKE_IGNORED
            caseCourier->readNow();
#endif
        }
        if(!cases->casePokePending||!crowd||(cases->casePokeAt&&now-cases->casePokeAt<CasePokeEveryMs))return;
        if(!cache.available)return;
        if(crowd->client().signal(ds::broadcast::SignalKind::CasesChanged,++cases->casePokeSerial,0,cache.local.position,now)){
            cases->casePokePending=false;cases->casePokeAt=now;++casePokesSent;
            if(caseLog("poke",now,10000))note(("CASES poke sent ("+std::to_string(casePokesSent)+" so far, "+std::to_string(casePokesGot)+" heard)\n").c_str());}
        else if(!crowd->client().online())cases->casePokePending=false;   // alone on the server: nobody to tell
    }
    bool Runtime::moveCargo(uint32_t index,uint64_t handle,const std::array<double,3>& at){
        // The game's placing call (2cb2e00, research H7b): place and entity together; the case keeps its rotation.
        if(!cargoPlace||!sampler||index>=mod::cargo::MaxRecords)return false;
        uint64_t manager=0,vtable=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)return false;
        uint8_t head[0x78]{};if(!mod::cargo::readRecordField(*sampler,manager,index,0,head,sizeof head))return false;
        uint64_t is=0,item=0;std::memcpy(&is,head+mod::game::DSBaggage2::Handle,8);std::memcpy(&item,head+mod::game::DSBaggage2::Item,8);
        if(is!=handle||!item||head[mod::game::DSBaggage2::Where]!=mod::cargo::InWorld)return false;
        mod::puppet::Transform t;t.position=at;std::memcpy(t.rotation.data(),head+mod::game::DSBaggage2::Rotation,36);
        cargoPlace(manager+mod::game::DSBaggage2Manager::Records+mod::game::DSBaggage2Manager::RecordStride*index,t);return true;}
    bool Runtime::writeCargo(uint32_t index,uint64_t slot,unsigned offset,const float* values){
        if(!sampler||index>=mod::cargo::MaxRecords||(offset!=mod::game::DSBaggage2::Life&&offset!=mod::game::DSBaggage2::Amount)||!std::isfinite(values[0])||
           (offset==mod::game::DSBaggage2::Life&&!std::isfinite(values[1]))||(offset==mod::game::DSBaggage2::Amount&&(values[0]<=0||values[0]>1e6f)))return false;
        uint64_t manager=0,vtable=0;
        if(!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)return false;
        uint64_t handle=0,item=0;
        if(!mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Handle,&handle,8)||!mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Item,&item,8)||handle!=slot||!item)return false;
#ifdef _WIN32
        std::memcpy(reinterpret_cast<void*>(manager+mod::game::DSBaggage2Manager::Records+uint64_t(mod::game::DSBaggage2Manager::RecordStride)*index+offset),values,offset==mod::game::DSBaggage2::Life?8:4);
        return true;
#else
        return false;
#endif
    }
    void Runtime::tickCaseLedger(uint64_t now){
        using namespace mod::caseledger;
        if(!config.caseLedger||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!caseCourier){
#ifndef MOD_FAKE_NETWORK
            if(!cargoCreate||!cargoGive||!cargoDelete||!cargoManagerSlot){
                if(!cases->caseUnavailableNoted){cases->caseUnavailableNoted=true;note("CASES unavailable: the game's cargo calls were not found\n");
                    health.unavailable("case_ledger","cannot find the game's cargo functions, so story cases and cargo are not shared; your own cargo works as usual",mod::nowMs());}
                return;}
            cases->caseRecords=[this](bool full){
                uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::vector<mod::cargo::Record>{};
                bool whole=false;auto r=cargoSnap.take(*sampler,manager,cargoManagerVtable,mod::nowMs(),mod::activeTimers().cargoFullScanMs,&whole);(void)full;
                if(!r.empty())worldCargoMark(r,whole);
                if(!jobGearSet.idle())r.erase(std::remove_if(r.begin(),r.end(),[this](const mod::cargo::Record& x){return jobGearSet.has(x.index,x.hash,x.position);}),r.end());   // arms and gear of a job are each player's own
                // The crates of a draft, or of a job he plays alone, are nobody else's. (Once others play along they stay in sight until the run is over.)
                if(!jobCargoSet.idle()&&!jobCargoShared)r.erase(std::remove_if(r.begin(),r.end(),[this](const mod::cargo::Record& x){return jobCargoSet.has(x.index,x.hash,x.position);}),r.end());
                // A start from the host's save names its gear in the first hello (joiner cargo): the case type of the records that can be gear.
                if(!config.joinerOrigin.empty())for(auto& x:r)if(!x.mission&&mod::cargo::gearKind(mod::cargo::kind(x))&&x.def&&x.caseType==mod::cargo::NoCase){
                    uint8_t c=0;if(sampler->read(x.def+mod::game::DSGameBaggageListItem::TypeOfCase,&c,1))x.caseType=c;}
                return r;};
            cases->caseTag=[this](uint32_t index,uint64_t slot,const mod::worldcargo::Guid& g){
                uint64_t manager=0,vtable=0,handle=0,item=0;mod::worldcargo::Guid before{},after{};
                if(index>=mod::cargo::MaxRecords||!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable||
                   !mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Handle,&handle,8)||handle!=slot||!mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Item,&item,8)||!item||
                   !mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Origin,before.data(),16)||(!mod::worldcargo::id(before).empty()&&before!=g))return false;
#ifdef _WIN32
                std::memcpy(reinterpret_cast<void*>(manager+mod::game::DSBaggage2Manager::Records+mod::game::DSBaggage2Manager::RecordStride*index+mod::game::DSBaggage2::Origin),g.data(),16);
                return mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Origin,after.data(),16)&&after==g;
#else
                return false;
#endif
            };
            cases->caseMake=[this](uint32_t hash,const std::array<double,3>& p){mod::puppet::Transform t;t.position=p;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(hash,t);};
            cases->caseAdd=[this](uint32_t hash){cargoGive(hash);};
            cases->caseRemove=[this](uint32_t index){cargoDelete(index);};
            cases->caseWrite=[this](uint32_t index,uint64_t slot,unsigned offset,const float* values){return writeCargo(index,slot,offset,values);};
            cases->caseMove=[this](uint32_t index,uint64_t slot,const std::array<double,3>& at){return moveCargo(index,slot,at);};
            // Into a MULE post, a locker or a place on Sam with the game's own calls (worldpost::place): the remove and add of `wcargo take`, bound only when their
            // first bytes are the pinned image's.
            cases->caseIntoPost=[this](uint32_t index,uint64_t handle,const std::string& carrier)->std::string{
                const auto to=mod::worldpost::holder(carrier);if(!to)return "not a place for cargo";
                if(to->type==mod::worldpost::CarrierSam){const auto sam=mod::worldpost::onSam(*sampler,anchorNow().entity);return sam?intoHolder(index,handle,0,to->slot,{*sam}):std::string("Sam's carrier is not readable");}
                return intoHolder(index,handle,to->construction,to->slot,to->type==mod::worldpost::CarrierTerminal?cases->lockerPoints:cases->mulePostPoints);
            };
            cases->caseMakeUnit=[this](const mod::caseledger::Action& a,const std::array<double,3>& at){
                needOrderCaseCreate();if(!orderCaseCreate)return false;
                mod::orderload::Case c;c.tag.mission=a.mission;c.tag.unit=uint8_t(a.unit);c.tag.type=a.type;c.tag.flags=a.flags;c.tag.item=a.item;
                c.tag.life[0]=a.life[0];c.tag.life[1]=a.life[1];c.name=a.hash;c.id=mod::orderload::handle(a.mission,uint8_t(a.unit));
                c.position=at;c.rotation={1,0,0,0,1,0,0,0,1};return orderCaseCreate(c);};
            cases->caseVeto=[this](uint32_t index,uint64_t slot,bool on){
                // The game's candidate scans (E, grab, the cargo menu) skip a record with +204 bit 31 (research H4b, live
                // 2026-12-02). Written in place on the game thread, only to the record that still has this handle.
                if(index>=mod::cargo::MaxRecords)return false;
                uint64_t manager=0,vtable=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)return false;
                uint64_t handle=0,item=0;
                if(!mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Handle,&handle,8)||!mod::cargo::readRecordField(*sampler,manager,index,mod::game::DSBaggage2::Item,&item,8)||handle!=slot||!item)return false;
#ifdef _WIN32
                auto* flags=reinterpret_cast<uint32_t*>(manager+mod::game::DSBaggage2Manager::Records+uint64_t(mod::game::DSBaggage2Manager::RecordStride)*index+mod::game::DSBaggage2::Flags);
                *flags=on?(*flags|0x80000000u):(*flags&0x7fffffffu);
                return true;
#else
                return false;
#endif
            };
#else
            cases->caseRecords=[this](bool){return fakeLedger;};
            cases->caseTag=[this](uint32_t index,uint64_t slot,const mod::worldcargo::Guid& g){
                for(auto& r:fakeLedger)if(r.index==index&&r.slot==slot)return mod::worldcargo::tag(r.origin,g);
                return false;};
            cases->caseMake=[this](uint32_t hash,const std::array<double,3>& p){
                mod::cargo::Record r;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;r.hash=hash;r.position=p;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;fakeLedger.push_back(r);};
            cases->caseAdd=[this](uint32_t hash){
                mod::cargo::Record r;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;r.hash=hash;r.position=swapAxes(cache.local.position);r.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;r.carrier=mod::cargo::CarrierPlayer;r.carrierId=0;fakeLedger.push_back(r);};
            cases->caseRemove=[this](uint32_t index){for(auto it=fakeLedger.begin();it!=fakeLedger.end();++it)if(it->index==index){fakeLedger.erase(it);break;}};
            cases->caseMove=[this](uint32_t index,uint64_t slot,const std::array<double,3>& at){for(auto& r:fakeLedger)if(r.index==index&&r.slot==slot&&mod::cargo::location(r)==mod::cargo::InWorld){r.position=at;return true;}return false;};
            cases->caseMakeUnit=[this](const mod::caseledger::Action& a,const std::array<double,3>& at){
                mod::cargo::Record r;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;r.hash=a.hash;r.position=at;r.state=uint32_t(mod::cargo::InWorld)<<8|5;
                r.mission=a.mission;r.unit=uint8_t(a.unit);r.item=a.item;r.type=a.type;r.flags=1u<<20;fakeLedger.push_back(r);return true;};
            cases->caseVeto=[this](uint32_t index,uint64_t slot,bool on){for(auto& r:fakeLedger)if(r.index==index&&r.slot==slot){r.flags=on?(r.flags|0x80000000u):(r.flags&0x7fffffffu);return true;}return false;};
            cases->caseWrite=[this](uint32_t index,uint64_t slot,unsigned offset,const float* values){
                for(auto& r:fakeLedger)if(r.index==index&&r.slot==slot){
                    if(offset==0x30){r.life[0]=values[0];r.life[1]=values[1];return true;}
                    if(offset==0x100){r.amount=values[0];return true;}}
                return false;};
#endif
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+api::Cases,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            // Make refs of this run: milliseconds since 1970 times 1000 (a run makes far fewer than 1000 cases a millisecond).
            Config cc;cc.worldCargo=config.shareWorldCargo;cc.origin=config.joinerOrigin;cc.generation=config.joinerGeneration;cc.prefer=config.joinerCargo;if(config.joinerRestoreKey)cc.restoreKey=keyName(config.joinerRestoreKey);cc.refBase=uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())*1000;
            cc.homeAfterMs=mod::activeTimers().caseHomeAfterMs;
            caseCore=std::make_unique<Core>(cc);ownStart();endedStart();savedStart();
            caseCourier=std::make_unique<Courier>(
                [=](const std::string& query){auto r=mod::strand::get(address,port,target+query,token,mod::strand::ConnectMs);return Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note(("CASES on: cargo is shared through the server's case ledger"+std::string(config.shareWorldCargo?"; generated lost cargo is shared too (share_world_cargo)":"")+"\n").c_str());
        }
        const uint32_t caseRun=[&]{using S=mod::jobs::State;const auto* r=jobGlue?jobGlue->runner():nullptr;return r&&(r->state()==S::Held||r->state()==S::Running||r->state()==S::Suspended)?r->team():0;}();
        // The run of a job he is in: whose crates his game shows, and the server keeps while anyone is in it. When it began is for whoever began it to say: the same job
        // started again has the same number, and crates of its own.
        const uint64_t caseTurn=caseRun?jobGlue->serial():0;int64_t caseStart=0;
        if(caseRun&&jobBegan.first!=caseTurn)jobBegan={caseTurn,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()};
        if(caseRun&&jobGlue->mayHost()&&!jobGlue->runner()->isLate())caseStart=jobBegan.second;
        caseCourier->inRun(caseRun,caseStart,caseTurn);
        // The answers and feeds that came in since the last tick, whatever the game is doing.
        for(auto& a:caseCourier->answers()){
            auto sent=cases->caseSent.find(a.tag);CaseState::CaseSent what;if(sent!=cases->caseSent.end()){what=sent->second;cases->caseSent.erase(sent);}
            ++caseCount.sent;
            const std::string line=std::string(opName(what.op));
#ifndef MOD_MUTANT_CASES_POKE_NOT_SENT
            if(a.status==200)casePokeWanted(what.op);
#endif
            if(what.op==Op::Hello){
                auto h=parseHello(a.status,a.body);
                for(auto& x:h.answers)if(x.hasCase&&x.c.where=="porter"&&!x.c.holder.empty())caseAccount=x.c.holder;
                note(("CASES hello answered: status "+std::to_string(a.status)+", "+std::to_string(h.answers.size())+" answers\n").c_str());}
            else{
                auto r=parseReply(a.status,a.body);
                // This porter's account on the server is not told to the mod: it is what the server says of him in an answer
                // that succeeded (the owner of a case he made, the holder after his take, the lease after his reserve).
                if(r.ok){
                    if(what.op==Op::Make&&!r.c.owner.empty()&&!r.existing)caseAccount=r.c.owner;   // not the owner of a unit another game made
                    else if(what.op==Op::Take&&!r.c.holder.empty())caseAccount=r.c.holder;
                    else if(what.op==Op::Reserve&&!r.c.lease.empty())caseAccount=r.c.lease;}
                const bool chatty=what.op==Op::Reserve||what.op==Op::Release||what.op==Op::Life;
                if(a.status!=200||!chatty||caseLog(line+what.id,now,10000))
                    // A refusal says what was asked, where the porter stood and the server's whole answer (the case in it says why).
                    note((mod::caseledger::answerLine(line,(what.id.empty()&&r.hasCase?r.c.id:what.id)+(what.op==Op::Life?" ("+std::to_string(what.count)+" cases)":std::string()),a.status==200?std::string():what.asked,a.status,a.body)+"\n").c_str());}
            if(what.op==Op::Give){auto g=cases->caseGiveTo.find(a.tag);
                if(g!=cases->caseGiveTo.end()){if(a.status==200){const std::string t="You handed your cargo to "+g->second+".";storyLines.push_back(unicode::units(t));}cases->caseGiveTo.erase(g);}}
            caseCore->reply(a.tag,a.status,a.body,now);
            if(what.op==Op::Hello)ownSettled();
            auto reply=parseReply(a.status,a.body);if(reply.hasCase&&!reply.c.id.empty()&&(reply.c.id[0]=='w'||reply.c.id[0]=='g')&&cases->worldCargoSet.insert(reply.c.id).second){mod::worldcargo::set(config.shareWorldCargo&&cases->worldCargoOn,cases->worldCargoSet);worldCargoSave();}}
        for(auto& f:caseCourier->feeds()){
            if(f.status==403){if(!cases->worldCargoSet.empty()){cases->worldCargoSet.clear();worldCargoSave();}cases->worldCargoOn=false;mod::worldcargo::set(false,{});Feed off;off.read=true;off.on=false;off.worldOn=false;caseCore->feed(off,now);}
            ++caseCount.fed;
            if(!cases->caseFeedNoted&&f.feed.read){cases->caseFeedNoted=true;note(("CASES the server lists "+std::to_string(f.feed.cases.size())+" cases near this porter"+(f.feed.on?"":" (cargo is off there)")+"\n").c_str());}
            if(f.feed.read&&!f.feed.me.empty())caseAccount=f.feed.me;   // a porter who has only been given cases knows his account from the read
            if(f.feed.read){cases->worldCargoOn=f.feed.on&&f.feed.worldOn;
                if(f.feed.worldSetKnown){
                    if(f.feed.full){cases->worldCargoSnapshot.clear();cases->worldCargoSnapshotPending=true;}
                    bool changed=false;for(auto& id:f.feed.worldSet)changed=cases->worldCargoSet.insert(id).second||changed;
                    if(cases->worldCargoSnapshotPending){cases->worldCargoSnapshot.insert(f.feed.worldSet.begin(),f.feed.worldSet.end());if(!f.feed.more){changed=changed||cases->worldCargoSet!=cases->worldCargoSnapshot;cases->worldCargoSet=std::move(cases->worldCargoSnapshot);cases->worldCargoSnapshotPending=false;}}
                    if(changed)worldCargoSave();}
                mod::worldcargo::set(config.shareWorldCargo&&cases->worldCargoOn,cases->worldCargoSet);}
            caseCore->feed(f.feed,now);cases->caseReadAt=0;}
        const auto denied=mod::worldcargo::denied();if(denied!=cases->worldCargoDenied){cases->worldCargoDenied=denied;noteLimited("wveto",5000,"WCARGO creation veto: "+std::to_string(denied)+" claimed or retired creations suppressed");}
        tickCasePoke(now);
        // The key that gives the items put aside at the join back (joiner cargo): a press asks the server; they arrive as cases on the back.
        if(config.joinerRestoreKey&&caseCore){const bool down=modKey(config.joinerRestoreKey)&&!(chatBox&&chatBox->typing());
            if(down&&!joinerRestoreDown){caseCore->restore();note("JOINER restore asked: the server gives back what was put aside\n");}
            joinerRestoreDown=down;}
#ifndef MOD_FAKE_NETWORK
        // Count the game's loading screens (rising edges) on every call: the ledger tick below may not run during a load, and
        // loading the same save twice leaves the same handles and porter entity.
        bool cargoMenu=false;
        if(sampler){
            const auto u=mod::ui::read(*sampler,sampler->base,cache.available);cargoMenu=mod::ui::cargoMenuOpen(u);
            if(u.flagsKnown){
                const bool loading=((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))!=0;
                if(loading&&!cases->caseLoadingNow)++cases->caseLoads;
                cases->caseLoadingNow=loading;}}
#endif
#ifndef MOD_FAKE_NETWORK
        // The cargo menu is a game event too. What the porter sets down in it is said at once (the others see it), nothing more.
        if(inEvent&&cargoMenu&&!cases->caseLoadingNow&&now-cases->caseReadAt>=250){
            cases->caseReadAt=now;
            auto said=caseCore->menuTick(cases->caseRecords(true),now);
            for(auto& q:said.requests){cases->caseSent[q.tag]={q.op,q.id,0,caseAsked(q,q.at)};
                note(("CASES "+std::string(opName(q.op))+" "+q.id+(q.id.empty()?"":" ")+"said from the open cargo menu\n").c_str());}
            if(!said.requests.empty())caseCourier->send(std::move(said.requests));
            return;}
#endif
        // The scenes after a hand-in and the private room behind them: the friends hear at once that the cases are delivered, not when this player is back in play.
        if((inEvent||cache.gated)&&!cases->caseLoadingNow&&!caseCompleted.empty()&&now-cases->caseReadAt>=250){
            cases->caseReadAt=now;
            auto said=caseCore->sceneTick(caseCompleted,now);
            for(auto& l:said.log)note(("CASES "+l+"\n").c_str());
            for(auto& q:said.requests)cases->caseSent[q.tag]={q.op,q.id,0,caseAsked(q,q.at)};
            if(!said.requests.empty())caseCourier->send(std::move(said.requests));
            return;}
        // Nothing is done to the game while it is not in play.
        if(!cache.available||cache.gated||inEvent)return;
#ifndef MOD_FAKE_NETWORK
        {   // Every frame: the record his E would take (pickuptarget.h) and where it lies. The moment it reaches his back the ledger
            // runs at once (no 250 ms wait), so the take (the claim) leaves in that frame and the poke tells the others.
            uint64_t manager=0;std::string why;std::optional<mod::pickuptarget::Target> t;
            if(sampler&&sampler->read(cargoManagerSlot,&manager,8)&&manager)t=mod::pickuptarget::read(*sampler,sampler->base,anchorNow().entity,manager,why);
            else why="the cargo manager is not readable";
            uint8_t where=0;
            if(cases->caseWatchIndex>=0&&manager&&sampler->read(manager+mod::game::DSBaggage2Manager::Records+mod::game::DSBaggage2Manager::RecordStride*uint64_t(cases->caseWatchIndex)+mod::game::DSBaggage2::Where,&where,1)){
                if(cases->caseWatchWhere==mod::cargo::InWorld&&where==mod::cargo::OnPorter){cases->caseReadAt=0;
                    if(caseLog("pickedup",now,5000))note(("CASES picked up record "+std::to_string(cases->caseWatchIndex)+": the ledger runs at once\n").c_str());}
                cases->caseWatchWhere=where;}
            if(t&&t->candidate>=0&&t->candidate!=cases->caseWatchIndex){cases->caseWatchIndex=t->candidate;cases->caseWatchWhere=0;
                // What the porter's E would take, for a live check of a pick-up that does nothing: the record's item, category, condition and
                // the game's own flags (+204: bit 31 is the veto, 0x300 hides it from the scans) and the case it is.
                if(manager){uint32_t hash=0,flags=0;uint8_t cat=0,loc=0;float life[2]{};const uint64_t rec=manager+mod::game::DSBaggage2Manager::Records+mod::game::DSBaggage2Manager::RecordStride*uint64_t(cases->caseWatchIndex);
                    sampler->read(rec+mod::game::DSBaggage2::Hash,&hash,4);sampler->read(rec+mod::game::DSBaggage2::Flags,&flags,4);sampler->read(rec+mod::game::DSBaggage2::Category,&cat,1);sampler->read(rec+mod::game::DSBaggage2::Where,&loc,1);sampler->read(rec+mod::game::DSBaggage2::Life,life,8);
                    std::string id;if(caseCore){uint64_t h=0;if(sampler->read(rec+mod::game::DSBaggage2::Handle,&h,8))id=caseCore->caseOf(h);}
                    char line[256];std::snprintf(line,sizeof line,"CASES pickup candidate record %d item %u cat %u loc %u life %g,%g flags 0x%x case %s\n",cases->caseWatchIndex,hash,unsigned(cat),unsigned(loc),life[0],life[1],flags,id.empty()?"-":id.c_str());
                    if(caseLog("candidate",now,1000))note(line);}}
            if(!t&&cases->caseTargetAt++==0)note(("CASES pickup target unknown: "+why+"\n").c_str());
        }
#endif
        if(now-cases->caseReadAt<250)return;
        cases->caseReadAt=now;
        const bool full=!cases->caseFullAt||now-cases->caseFullAt>=mod::activeTimers().cargoFullScanMs;if(full)cases->caseFullAt=now;   // the fake world's reader; the game's is cargoSnap's
#ifndef MOD_FAKE_NETWORK
        {auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;}
#endif
        Tick in;in.records=cases->caseRecords(full);
#ifndef MOD_FAKE_NETWORK
        if(in.records.empty())return;
#endif
        in.run=caseRun;in.start=caseStart;in.turn=caseTurn;
        if(jobCargoShared){in.coming=jobCargoSet.coming();for(auto& r:in.records)if(const auto* crate=jobCargoSet.of(r.index,r.hash,r.position))in.crates[r.slot]=crate->number;}
        for(auto& r:in.records)r.position=swapAxes(r.position);
#ifdef MOD_FAKE_NETWORK
        in.missions=fakeMissions;
#else
        in.missions=caseMissions;in.completed=caseCompleted;
#endif
        for(auto& [m,x]:in.missions)x.destination=swapAxes(x.destination);
        {std::string line;for(auto& [m,x]:in.missions){line+=" "+std::to_string(m)+"("+std::to_string(x.delivered.size())+" delivered"+(x.hasDestination?", destination known":"")+")";}
         if(line!=cases->caseMissionsNoted){cases->caseMissionsNoted=line;note(("CASES orders under way:"+(line.empty()?std::string(" none"):line)+"\n").c_str());}}
        in.porter=cache.local.position;in.porterKnown=true;in.area=int64_t(gameArea);in.account=caseAccount;in.now=now;in.world=anchorNow().entity;in.loads=cases->caseLoads;
        in.mules=cases->mulesRun;for(auto& m:in.mules)m.at=swapAxes(m.at);
        in.posts=cases->mulePosts;for(auto& p:in.posts)p.at=swapAxes(p.at);
        for(const auto& o:othersShown){const auto& q=o.render.state.position;if(o.connected&&std::isfinite(q[0])&&std::isfinite(q[1])&&std::isfinite(q[2]))in.others.push_back(q);}
#ifndef MOD_FAKE_NETWORK
        // Where his locker is, while something of his is to go back into one: the facility's private slot, as the ledger names it.
        if(caseCore->needsLockers()){
            if(!cases->lockersAt||now-cases->lockersAt>=10000){cases->lockersAt=now;cases->lockers.clear();std::string why;
                cases->lockerPoints=mod::worldpost::points(*sampler,&why,mod::worldpost::CarrierTerminal);
                for(auto& p:cases->lockerPoints)cases->lockers.push_back({"term-"+std::to_string(p.construction)+"-"+std::to_string(unsigned(mod::worldpost::SlotPrivate)),swapAxes(p.at)});
                noteLimited("lockers",60000,"CASES lockers here: "+std::to_string(cases->lockers.size())+(why.empty()?std::string():" ("+why+")"));}
            in.lockers=cases->lockers;}
#endif
#ifdef MOD_FAKE_NETWORK
        in.menu=Menu::Closed;   // the fake porter has no cargo menu: a pick-up is reported at once
#else
        in.menu=Menu::Unknown;  // the runtime does not read the cargo menu yet: the core's 0.5 m walk rule
#endif
        caseCourier->place(in.area,in.porter[0],in.porter[2]);
        // An item given to the porter that no record shows after 8 s: put on the ground at his feet instead.
        for(auto it=cases->caseGives.begin();it!=cases->caseGives.end();){
            bool seen=false;for(auto& r:in.records)if(caseCore->caseOf(r.slot)==it->id)seen=true;
            if(seen){it=cases->caseGives.erase(it);continue;}
            if(now-it->at>=AddWaitMs){++caseCount.failed;health.fail("case_ledger","a case given to you did not appear in the game",mod::nowMs());note(("CASES no record of "+it->id+" appeared after 8 s: set down at their feet\n").c_str());
                // For a kind it does not take (boots) the game's give leaves a record nowhere: at the world's very origin, no case of anybody.
                for(auto& r:in.records)if(r.hash==it->hash&&mod::cargo::location(r)==mod::cargo::InWorld&&r.position==std::array<double,3>{}&&caseCore->caseOf(r.slot).empty()){
                    note(("CASES the give left record "+std::to_string(r.index)+" at the world's origin: removed\n").c_str());cases->caseRemove(r.index);}
                caseCore->addFailed(it->id,now);it=cases->caseGives.erase(it);continue;}
            ++it;}
        caseLoseWatch(in.records,now);
        auto out=caseCore->tick(in);
        if(now>=cases->endedAt+EndedEveryMs){cases->endedAt=now;endedSave();}
        for(auto& q:out.requests){
            cases->caseSent[q.tag]={q.op,q.op==Op::Life&&!q.lives.empty()?q.lives[0].id:q.id,q.op==Op::Life?q.lives.size():0,caseAsked(q,in.porter)};
            if(q.op==Op::Hello)note(("CASES hello sent: "+std::to_string(q.held.size())+" carried items\n").c_str());}
        caseCourier->send(std::move(out.requests));
#ifndef MOD_FAKE_NETWORK
        std::optional<std::vector<mod::orders::Order>> arrivalOrders;
#endif
        for(auto& a:out.actions){
            std::ostringstream o;
            switch(a.kind){
            case Action::ReplaceMule:{
                mod::mulecargo::Replacement r;r.id=a.id;r.index=a.index;r.handle=a.slot;r.carrier=a.carrierId;r.hash=a.hash;r.amount=a.amount;r.friendly=a.type==5;for(auto& x:in.records)if(x.slot==a.slot){r.oldHash=x.hash;break;}
                if(!mod::puppet::nativeMuleCargoReplace(*sampler,cargoManagerSlot,cargoManagerVtable,r,[this](const char* s){note(s);}))health.fail("mule_cargo","a MULE's cargo could not be replaced",mod::nowMs());break;}
            case Action::Create:{
                const auto at=a.atFeet?swapAxes(in.porter):swapAxes(a.at);
                if(a.unit>=0){if(!cases->caseMakeUnit||!cases->caseMakeUnit(a,at)){++caseCount.failed;health.fail("order_cargo","the game refused to make a friend's case",mod::nowMs());{const auto n=++cases->caseRefusals[a.id];if(!(n&(n-1)))note(("CASES create "+a.id+" refused by the game's order cargo creator"+(n>1?" ("+std::to_string(n)+" times)":"")+"\n").c_str());}break;}}
                else cases->caseMake(a.hash,at);
                ++caseCount.created;
                o<<"CASES create "<<a.id<<" item "<<a.hash<<" at "<<at[0]<<","<<at[1]<<","<<at[2]<<(a.atFeet?" (their feet)":"")<<(a.unit>=0?" (unit of its order)":"")<<(a.post.empty()?"":a.post.compare(0,5,"post-")==0?" (lies at the MULE post "+a.post+", where a MULE delivered it)":" (for their locker "+a.post+")")<<"\n";note(o.str().c_str());break;}
            case Action::Arrive:{
#ifndef MOD_FAKE_NETWORK
                // The story view can be one tick behind a hand-in. Re-read before a case is made.
                if(!arrivalOrders)arrivalOrders=orderSnap.orders(*sampler,sampler->base,now,0);
                if(!mod::caseledger::arrivalOrderUnderWay(*arrivalOrders,a.mission)){
                    noteLimited("case-arrive-order",5000,"CASES arrive "+a.id+" deferred: no current order in progress");
                    break;
                }
#endif
                const auto floor=layPlace(swapAxes(a.goal),unsigned(a.unit));
                const auto at=floor?*floor:swapAxes(a.at);
#ifndef MOD_MUTANT_CASES_WIRE_NO_ARRIVE
                if(!cases->caseMakeUnit||!cases->caseMakeUnit(a,at)){++caseCount.failed;health.fail("order_cargo","the game refused to make a friend's case",mod::nowMs());{const auto n=++cases->caseRefusals[a.id];if(!(n&(n-1)))note(("CASES arrive "+a.id+" refused by the game's order cargo creator"+(n>1?" ("+std::to_string(n)+" times)":"")+"\n").c_str());}break;}
#endif
                ++caseCount.arrived;
                o<<"CASES arrive "<<a.id<<" at "<<at[0]<<","<<at[1]<<","<<at[2]<<": the group delivered it, this game's copy waits at the destination"<<(floor?"":" (its floor is not known)")<<"\n";note(o.str().c_str());break;}
            case Action::IntoPost:{
                const std::string why=cases->caseIntoPost?cases->caseIntoPost(a.index,a.slot,a.post):std::string("no post calls here");
                o<<"CASES into "<<a.post<<" "<<a.id<<" record "<<a.index<<": "<<(why.empty()?std::string("in it"):"left where it is ("+why+")")<<"\n";note(o.str().c_str());break;}
            case Action::AddToPorter:
                cases->caseAdd(a.hash);++caseCount.added;cases->caseGives.push_back({a.id,a.hash,now});
                o<<"CASES add "<<a.id<<" item "<<a.hash<<" to their load\n";note(o.str().c_str());break;
            case Action::Delete:
                if(a.mission&&orderStripHold(a,now))break;
#ifndef MOD_MUTANT_CASES_WIRE_NO_DELETE
                cases->caseRemove(a.index);
#endif
                ++caseCount.deleted;caseRepeated("deleted",a.id.empty()?"record "+std::to_string(a.index):a.id,now);
                if(caseLog("delete"+std::to_string(a.slot),now,5000)){o<<"CASES delete record "<<a.index<<" item "<<a.hash<<"\n";note(o.str().c_str());}
                break;
            case Action::Move:{
#ifndef MOD_MUTANT_CASES_WIRE_NO_MOVE
                const auto at=swapAxes(a.at);
                if(cases->caseMove(a.index,a.slot,at)){++caseCount.moves;caseRepeated("moved",a.id.empty()?"record "+std::to_string(a.index):a.id,now);
                    if(caseLog("move"+std::to_string(a.slot),now,5000)){o<<"CASES move "<<a.id<<" record "<<a.index<<" to "<<at[0]<<","<<at[1]<<","<<at[2]<<"\n";note(o.str().c_str());}}
                else if(caseLog("movemiss",now,5000))note("CASES move not applied: the record changed or no place call\n");
#endif
                break;}
            case Action::Veto:
#ifndef MOD_MUTANT_CASES_WIRE_NO_VETO
                if(cases->caseVeto(a.index,a.slot,a.on)){++caseCount.vetoes;caseRepeated("veto set",a.id.empty()?"record "+std::to_string(a.index):a.id,now);
                    if(caseLog("veto"+std::to_string(a.slot),now,5000)){o<<"CASES veto record "<<a.index<<(a.on?" on":" off")<<"\n";note(o.str().c_str());}}
                else if(caseLog("vetomiss",now,5000))note("CASES veto not applied: the record changed\n");
#endif
                break;
            case Action::SetLife:
#ifndef MOD_MUTANT_CASES_WIRE_NO_LIFE
                if(cases->caseWrite(a.index,a.slot,0x30,a.life)){++caseCount.setlife;caseRepeated("life written",a.id.empty()?"record "+std::to_string(a.index):a.id,now);
                    if(caseLog("setlife"+std::to_string(a.slot),now,5000)){o<<"CASES setlife "<<a.id<<" record "<<a.index<<" life "<<a.life[0]<<","<<a.life[1]<<"\n";note(o.str().c_str());}}
                else if(caseLog("lifemiss",now,5000))note("CASES setlife not applied: the record changed or condition is invalid\n");
#endif
                break;
            case Action::Tag:{
                mod::worldcargo::Guid g{};if(mod::worldcargo::guid(a.id,g)&&cases->caseTag&&cases->caseTag(a.index,a.slot,g))noteLimited("tag"+a.id,5000,"WCARGO tag verified "+a.id+" record "+std::to_string(a.index));
                else noteLimited("tagmiss"+a.id,5000,"WCARGO tag not verified "+a.id+"; reconciliation remains on");
                break;}
            case Action::SetAmount:
#ifndef MOD_MUTANT_CASES_WIRE_NO_AMOUNT
                if(cases->caseWrite(a.index,a.slot,0x100,&a.amount)){++caseCount.setamount;
                    o<<"CASES setamount "<<a.id<<" record "<<a.index<<" amount "<<a.amount<<"\n";note(o.str().c_str());}
                else if(caseLog("amountmiss",now,5000))note("CASES setamount not applied: the record changed or amount is invalid\n");
#endif
                break;
            default:
                ++caseCount.unapplied;
                if(caseLog(std::string("unapplied")+kindName(a.kind),now,5000))note((std::string("CASES ")+kindName(a.kind)+" not applied (unverified)\n").c_str());
                break;}}
        mod::puppet::nativeMuleAmountTick(*sampler,cargoManagerSlot,cargoManagerVtable,[this](const char* s){note(s);});
        orderStripTick(now);
        for(auto& l:out.log)note(("CASES "+l+"\n").c_str());
        for(auto& n:out.notices){
            ++caseCount.notices;note(("CASES notice: "+n+"\n").c_str());
            storyLines.push_back(unicode::units(n));}
    }
    // The order's state as the game's table has it now (not read: the fake game has no table).
    namespace {
        mod::orderstrip::Seen orderSeen(Runtime& r,uint64_t mission,const std::vector<mod::orders::Order>& orders){
            (void)r;for(auto& o:orders)if(o.id==mission)return {true,o.state,o.result};return {};}
    }
    bool Runtime::orderStripHold(const mod::caseledger::Action& a,uint64_t now){
#ifdef MOD_FAKE_NETWORK
        (void)a;(void)now;return false;
#else
        if(!sampler)return false;
        if(orderStrip.blocked(a.mission)){
            orderStrip.skippedOne();
            noteLimited("orderstrip-held"+std::to_string(a.mission),30000,"CASES delete of record "+std::to_string(a.index)+" held back: it is cargo of order "+std::to_string(a.mission)+", and deleting its cargo broke that order before in this world; the copy stays\n");
            return true;}
        orderStrip.deleted(a.mission,orderSeen(*this,a.mission,orderSnap.orders(*sampler,sampler->base,now)),double(now));
        return false;
#endif
    }
    void Runtime::orderStripTick(uint64_t now){
#ifndef MOD_FAKE_NETWORK
        if(!sampler)return;
        if(orderStripLoads!=cases->caseLoads){orderStripLoads=cases->caseLoads;orderStrip.newWorld();}   // a load: the orders are another world's
        if(!orderStrip.pending())return;
        const auto orders=orderSnap.orders(*sampler,sampler->base,now);
        for(auto& r:orderStrip.check(double(now),[&](uint64_t m){return orderSeen(*this,m,orders);})){
            note(("CASES "+r.line+"\n").c_str());
            if(r.broke)health.fail("order_cargo","removing a duplicate case took order "+std::to_string(r.mission)+" out of progress; its other copies are left alone",mod::nowMs());}
#else
        (void)now;
#endif
    }
    bool Runtime::caseHandOver(const mod::handover::Choice& choice,const std::optional<mod::handover::Near>& target,uint64_t now){
        using namespace mod::caseledger;
        if(!config.caseLedger||!caseCore||!caseCourier||choice.refused||choice.gear||!choice.hash)return false;
        uint64_t slot=0;for(auto& r:handSeen)if(r.index==choice.index&&r.hash==choice.hash){slot=r.slot;break;}
        if(!slot||caseCore->caseOf(slot).empty())return false;   // not a case of the ledger: the old hand-over
        auto say=[&](const std::string& t){storyLines.push_back(unicode::units(t));};
        if(!target){say("Nobody is near enough to hand cargo to.");return true;}
#ifndef MOD_MUTANT_CASES_WIRE_NO_GIVE
        auto q=caseCore->give(slot,"","porter",now);
        if(!q){say("This cargo is being moved: try again in a moment.");return true;}
        q->toRelay=mod::handover::hex(target->id);
        cases->caseSent[q->tag]={q->op,q->id,0,caseAsked(*q,cache.local.position)};cases->caseGiveTo[q->tag]=target->name.empty()?std::string("the other porter"):target->name;
        note(("CASES give "+q->id+" to "+q->toRelay+"\n").c_str());
        std::vector<Request> one;one.push_back(*q);caseCourier->send(std::move(one));
#else
        (void)target;
#endif
        return true;
    }
    // The game's crater table, read for the voidout reason of a lost case (voidoutlost_rules.h). Read only, whatever group_voidouts is
    // set to; the craters this mod queued for another player are told apart by their ids (craterReceived).
    void Runtime::caseCraterLook(uint64_t now,bool carrying){
        if(cases->voidLostLoads!=cases->caseLoads){cases->voidLostLoads=cases->caseLoads;cases->voidLost.forget();}   // a load: another world's table
        if(cases->voidLostAt&&now-cases->voidLostAt<(carrying?250u:1000u))return;   // every read while a case is on his back (the record may be freed a moment after the crater), else every second
        cases->voidLostAt=now;
        mod::voidoutlost::Table t;
#ifdef MOD_FAKE_NETWORK
        t=cases->fakeCraters;t.readable=true;
#else
        if(!sampler)return;
        const auto k=mod::voidout::read(*sampler,sampler->base,true);
        t.readable=k.readable;t.counter=k.counter;
        for(auto& c:k.craters)t.craters.push_back({c.id,c.position,c.radius});
#endif
#ifndef MOD_MUTANT_CASES_VOIDOUT_OFF
        cases->voidLost.look(t,craterReceived,now);
#endif
    }
    void Runtime::caseLoseWatch(const std::vector<mod::cargo::Record>& rs,uint64_t now){
        constexpr uint64_t DownWindowMs=30000;
        if(vitalsSeen.known&&vitalsSeen.dead)cases->caseDeadAt=now;
        caseCraterLook(now,!cases->caseCarried.empty());
        std::set<uint64_t> here;for(auto& r:rs)here.insert(r.slot);
        const bool down=cases->caseDeadAt&&now-cases->caseDeadAt<=DownWindowMs;
        // A carried case whose record the game freed is lost cargo when its porter went down (vitals) or a voidout of theirs happened
        // at the place they last carried it (a new local crater within a minute, inside its radius plus a margin): either order of
        // the two signals gives one `lose`, once.
        for(auto slot:cases->caseCarried)if(!here.count(slot)){
            const auto why=cases->voidLost.why(down,cases->caseCarriedAt,now);
            if(why==mod::voidoutlost::Why::None||!cases->voidLost.report(slot))continue;
#ifndef MOD_MUTANT_CASES_WIRE_NO_LOSE
            caseCore->lost(slot);
#endif
            const std::string id=caseCore->caseOf(slot);
            note(why==mod::voidoutlost::Why::Voidout?("CASES a carried case was lost in a voidout: "+(id.empty()?std::string("-"):id)+"\n").c_str():"CASES a carried case was made lost cargo by the game\n");}
        cases->caseCarried.clear();
        for(auto& r:rs)if(mod::cargo::location(r)==mod::cargo::OnPorter&&!caseCore->caseOf(r.slot).empty())cases->caseCarried.insert(r.slot);
        if(!cases->caseCarried.empty())cases->caseCarriedAt=swapAxes(cache.local.position);
    }
#ifdef MOD_FAKE_NETWORK
    // The fake world's cargo (mod_test_cases): "add HASH ground X Y Z" (game axes), "add HASH carried", "pick HASH" (the
    // nearest one on the ground goes onto the porter), "drop HASH" (a carried one onto the ground at his feet), "reload"
    // (every record gets a new slot handle: a load), "loadscreen" (a loading screen, nothing else changes), "clear".
    int Runtime::fakeLedgerCommand(const std::string& text){
        std::istringstream in(text);std::string verb;in>>verb;
        const auto here=swapAxes(cache.local.position);
        // A record with a mission and unit is a unit of an order (the game's story cargo: kind 5, the order's tag in its fields).
        auto fresh=[&](uint32_t hash,uint8_t where,const std::array<double,3>& at,uint64_t mission=0,int unit=-1){
            mod::cargo::Record r;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;r.hash=hash;r.position=at;r.state=uint32_t(where)<<8|(unit>=0?5:mod::cargo::SharedKind);
            if(where==mod::cargo::OnPorter){r.carrier=mod::cargo::CarrierPlayer;r.carrierId=0;}
            if(unit>=0){r.mission=mission;r.unit=uint8_t(unit);r.item=5;r.type=1;r.flags=1u<<20;}
            fakeLedger.push_back(r);};
        if(verb=="place"){
            std::string id;uint32_t hash=0;std::array<double,3> at{};in>>id>>hash>>at[0]>>at[1]>>at[2];mod::worldcargo::Guid g{};
            if(in.fail()||!hash||!mod::worldcargo::guid("w"+id,g))return 0;
            mod::cargo::Record r;r.origin=g;r.hash=hash;r.position=at;r.state=uint32_t(mod::cargo::InWorld)<<8;cases->fakeLocators["w"+id]=r;return 1;}
        if(verb=="stream"){
            for(auto& kv:cases->fakeLocators){bool exists=false;for(auto& r:fakeLedger)if(r.origin==kv.second.origin)exists=true;
                if(exists||mod::worldcargo::veto(config.caseLedger&&config.shareWorldCargo&&cases->worldCargoOn,cases->worldCargoSet,kv.second.origin))continue;
                auto r=kv.second;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;fakeLedger.push_back(r);}return 1;}
        // "crater X Y Z R": a voidout crater of R metres appears in this game's table (game axes), this porter's own; "craterremote X Y Z R":
        // the mod queued it for another player (group_voidouts), so it is never this porter's voidout.
        if(verb=="crater"||verb=="craterremote"){
            mod::voidoutlost::Crater k;float r=0;in>>k.at[0]>>k.at[1]>>k.at[2]>>r;if(in.fail()||!(r>0)||r>1000)return 0;
            k.radius=r;k.id=++cases->fakeCraters.counter;cases->fakeCraters.readable=true;cases->fakeCraters.craters.push_back(k);
            if(verb=="craterremote")craterReceived.insert(k.id);return 1;}
        if(verb=="loadscreen"){++cases->caseLoads;return 1;}   // a loading screen of the game with nothing else changed (the same save loaded again)
        if(verb=="add"){
            uint32_t hash=0;std::string where;in>>hash>>where;if(!hash)return 0;
            std::array<double,3> at=here;if(where!="carried"){in>>at[0]>>at[1]>>at[2];if(where!="ground"||in.fail())return 0;}
            uint64_t mission=0;int unit=-1;if(in>>mission>>unit){if(!mission||unit<0||unit>63)return 0;}else{mission=0;unit=-1;}
            fresh(hash,where=="carried"?mod::cargo::OnPorter:mod::cargo::InWorld,at,mission,unit);return 1;}
        // "order M open|close|deliver U|dest X Y Z": the fake game's order M under way (a row open), a row of it handed in, its destination.
        if(verb=="order"){
            uint64_t m=0;std::string what;in>>m>>what;if(!m)return 0;
            if(what=="open"){fakeMissions[m];return 1;}
            if(what=="close"){fakeStoryUnits.erase(m);return fakeMissions.erase(m)?1:0;}
            if(!fakeMissions.count(m))return 0;
            if(what=="deliver"){int u=-1;in>>u;if(u<0||u>63)return 0;fakeMissions[m].delivered.insert(uint8_t(u));return 1;}
            if(what=="dest"){std::array<double,3> at{};in>>at[0]>>at[1]>>at[2];if(in.fail())return 0;fakeMissions[m].hasDestination=true;fakeMissions[m].destination=at;return 1;}
            // "order M story N [no NUMBER cat CATEGORY name TEXT]": the story look reads it too, a main order of N units
            // (story co-op: storycases.h, ../world/storystate.h). The optional words are the order text the real reader
            // would report (ordernames.h), so the fake world exercises the wire to the server's document.
            if(what=="story"){
                int n=0;in>>n;if(n<1||n>64)return 0;fakeStoryUnits[m]=n;
                mod::storycases::OrderText text;std::string word;
                while(in>>word){
                    if(word=="no"){long long v=0;in>>v;if(in.fail()||v<0||v>1000000000)return 0;text.number=uint32_t(v);}
                    else if(word=="cat"){std::string c;in>>c;
                        if(c=="main")text.category=0;else if(c=="sub")text.category=1;else if(c=="standard_delivery")text.category=2;
                        else if(c=="standard_collection")text.category=3;else if(c=="race")text.category=8;else if(c=="firing_range")text.category=9;
                        else return 0;}
                    else if(word=="name"){if(!(in>>text.name))return 0;if(text.name.size()>128)return 0;}
                    else return 0;}
                fakeStoryTexts[m]=std::move(text);return 1;}
            return 0;}
        // "remove HASH": the game takes the record (a hand-in at its terminal).
        if(verb=="deliver"){
            uint32_t hash=0;in>>hash;for(auto it=fakeLedger.begin();it!=fakeLedger.end();++it)if(it->hash==hash&&mod::cargo::location(*it)==mod::cargo::OnPorter){if(caseCore)caseCore->delivered(it->slot);fakeLedger.erase(it);return 1;}return 0;}
        if(verb=="remove"){uint32_t hash=0;in>>hash;size_t before=fakeLedger.size();
            fakeLedger.erase(std::remove_if(fakeLedger.begin(),fakeLedger.end(),[&](const mod::cargo::Record& r){return r.hash==hash;}),fakeLedger.end());return fakeLedger.size()<before?1:0;}
        // "vehicle HASH [TYPE ID]", "shelf HASH", "back HASH": the game's own storage moves.
        if(verb=="vehicle"||verb=="shelf"||verb=="back"){
            uint32_t hash=0,id=131083;unsigned type=3;in>>hash;
            if(verb=="vehicle"){if(in>>type){if(!(in>>id)||!(type==2||type==3||type==4)||id>=0x1fffff)return 0;}}
            for(auto& r:fakeLedger)if(r.hash==hash){
                if(verb!="back"&&(mod::cargo::location(r)!=mod::cargo::OnPorter||r.carrier!=mod::cargo::CarrierPlayer))return 0;
                r.state=(r.state&0xff)|(uint32_t(mod::cargo::OnPorter)<<8);r.position=here;
                r.carrier=verb=="shelf"?14:verb=="back"?mod::cargo::CarrierPlayer:uint8_t(type);
                r.carrierId=verb=="shelf"?0x36001:verb=="back"?0:id;return 1;}
            return 0;}
        if(verb=="pick"||verb=="drop"){
            uint32_t hash=0;in>>hash;
            mod::cargo::Record* best=nullptr;double bd=1e18;
            for(auto& r:fakeLedger){
                if(r.hash!=hash)continue;
                const bool want=verb=="pick"?mod::cargo::location(r)==mod::cargo::InWorld&&!(r.flags&0x80000000u):mod::cargo::location(r)==mod::cargo::OnPorter;if(!want)continue;
                const double d=std::hypot(r.position[0]-here[0],r.position[1]-here[1],r.position[2]-here[2]);if(d<bd){bd=d;best=&r;}}
            if(!best)return 0;
            best->state=uint32_t(verb=="pick"?mod::cargo::OnPorter:mod::cargo::InWorld)<<8|(best->state&0xff);best->position=here;best->carrier=verb=="pick"?mod::cargo::CarrierPlayer:0;best->carrierId=verb=="pick"?0:0x1fffff;return 1;}
        if(verb=="life"||verb=="amount"){
            uint32_t hash=0;float a=0,b=0;in>>hash>>a;if(verb=="life")in>>b;
            if(in.fail()||!std::isfinite(a)||!std::isfinite(b))return 0;
            for(auto& r:fakeLedger)if(r.hash==hash){
                if(verb=="life"){r.life[0]=a;r.life[1]=b;}else r.amount=a;
                return 1;}
            return 0;}
        if(verb=="nudge"){   // the case lying here was pushed (game axes): "nudge HASH DX DY DZ"
            uint32_t hash=0;std::array<double,3> d{};in>>hash>>d[0]>>d[1]>>d[2];if(in.fail())return 0;
            for(auto& r:fakeLedger)if(r.hash==hash&&mod::cargo::location(r)==mod::cargo::InWorld){for(int k=0;k<3;++k)r.position[k]+=d[k];return 1;}
            return 0;}
        if(verb=="vanish"){   // the game freed a carried record (used up, or made lost cargo: the porter's state tells which)
            uint32_t hash=0;in>>hash;
            for(auto it=fakeLedger.begin();it!=fakeLedger.end();++it)if(it->hash==hash&&mod::cargo::location(*it)==mod::cargo::OnPorter){fakeLedger.erase(it);return 1;}
            return 0;}
        // "gen UID SEED HASH X Y Z": the generator UID makes its item (kind 0, no GUID, as live) lying at the place (game axes). "regen UID
        // [SEED]": it makes the same item again at the same place (the same round when no seed is given), only when none of its items exists.
        // "unlink UID": the game's node of that generator lets go of its record (the record stays).
        if(verb=="gen"||verb=="regen"){
            uint32_t uid=0;in>>uid;if(!uid)return 0;
            CaseState::FakeGen g;
            if(verb=="gen"){in>>g.seed>>g.hash>>g.at[0]>>g.at[1]>>g.at[2];if(in.fail()||!g.hash)return 0;}
            else{auto old=cases->fakeGens.find(uid);if(old==cases->fakeGens.end())return 0;g=old->second;uint32_t seed=0;if(in>>seed)g.seed=seed;
                for(auto& r:fakeLedger)if(r.generator==uid)return 0;}
            cases->fakeGens[uid]=g;
            if(mod::worldcargo::veto(config.caseLedger&&config.shareWorldCargo&&cases->worldCargoOn,cases->worldCargoSet,{},uid,g.seed))return 1;
            mod::cargo::Record r;r.slot=cases->fakeLedgerSlot+=0x10;r.index=cases->fakeLedgerNext++;r.hash=g.hash;r.position=g.at;r.state=uint32_t(mod::cargo::InWorld)<<8;r.generator=uid;r.round=g.seed;
            fakeLedger.push_back(r);return 1;}
        if(verb=="unlink"){uint32_t uid=0;in>>uid;bool any=false;for(auto& r:fakeLedger)if(r.generator==uid){r.generator=0;r.round=0;any=true;}return any?1:0;}
        if(verb=="reload"){for(auto& r:fakeLedger)r.slot=cases->fakeLedgerSlot+=0x10;return 1;}
        if(verb=="cache-reload"){cases->worldCargoSet.clear();worldCargoStart();return 1;}
        if(verb=="clear"){fakeLedger.clear();return 1;}
        return 0;
    }
#endif
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
