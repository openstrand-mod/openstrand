// The lab's puppet.cargo line interpreter (labverbs.h): one line from the command file, routed by its first word to the
// handlers that read that verb, each of which parses it once. Moved out of Runtime::tickOnce; the replies and effects are the
// ones the inline chain gave, in the same order.
#include "codepins.h"
#include "labpins.h"
#include "worldcargo.h"
#include "image.h"
#include "runtime.h"
#include "runtime_shots.h"
#include "corpse.h"
#include "labverbs.h"
#include "gamelayout.h"
#include "bt_layout.h"
#include "gazerhook.h"
#include "cargo_snapshot.h"
#include "recprobe.h"
#include "vehicleextra.h"
#include "worldlab.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
#ifndef COOP_RELEASE
    bool Runtime::labAssetReady(uint64_t porter) {
        const auto ui = mod::ui::read(*sampler, sampler->base, cache.available);
        return config.puppetProbe && porter && cache.available && ui.flagsKnown &&
               !((ui.flags | ui.next) & (mod::ui::LoadingMask | mod::ui::bit(13))) &&
               !inEvent && !photoGuard.paused();
    }

    void Runtime::tickLabAsset(uint64_t now) {
        const auto anchor = anchorNow();
        if (anchor.entity && anchor.entity != labAssetPorter) {
            labAsset.reset();
            note("ASSET forgot entity at porter change\n");
            return;
        }
        if (!labAssetReady(anchor.entity)) return;
        using Step = mod::held::AssetSpawn::Step;
        switch (labAsset->tick(now)) {
        case Step::Realized: {
            const auto path = mod::held::resourcePath(*sampler, labAsset->entity());
            note(("ASSET realized " + (path.empty() ? std::string("resource path unreadable") : path) + "\n").c_str());
            break;
        }
        case Step::TimedOut: note("ASSET load timed out\n"); labAsset.reset(); break;
        case Step::Failed: note("ASSET load failed\n"); labAsset.reset(); break;
        case Step::Lost: note("ASSET entity lost\n"); labAsset.reset(); break;
        default: break;
        }
    }

    void Runtime::runLabAsset(const std::string& line, uint64_t now) {
        const auto command = mod::held::parseAssetCommand(line, mod::runStamp());
        if (!command) {note("ASSET refused: expected assetspawn PATH GUID X Y Z STAMP or assetdrop STAMP\n");return;}
        const auto anchor = anchorNow();
        if (!labAssetReady(anchor.entity)) {note("ASSET refused: needs settled lab game\n");return;}
        if (command->drop) {
            if (labAsset && anchor.entity == labAssetPorter) labAsset->drop();
            labAsset.reset();
            note("ASSET release handled\n");
            return;
        }
        if (labAsset && labAsset->busy()) {note("ASSET refused: drop the current request first\n");return;}
        try {
            auto api = mod::held::nativeApi(*sampler,[this]{return labAssetPorter;},
                                           [this](const std::string& row){note(row.c_str());});
            labAssetPorter = anchor.entity;
            labAsset = std::make_unique<mod::held::AssetSpawn>(std::move(api));
            if (labAsset->begin(*command, now)) note("ASSET loading\n");
            else {labAsset.reset();note("ASSET native spawner refused\n");}
        } catch (const std::exception& error) {
            labAsset.reset();
            note((std::string("ASSET unavailable: ")+error.what()+"\n").c_str());
        }
    }
#endif

    // On the game thread only.
    std::optional<mod::huntertar::HunterSnapshot> Runtime::hunterSnapshot(){
        mod::huntertar::SnapshotLocks locks;locks.gameThread=true;
#ifdef _WIN32
        // Non-blocking shared SRW locks: the game's own convention for these lists (groupsigns.cpp does the same for
        // another manager). Try, never wait, so the game thread cannot block on the observer.
        locks.tryShared=[](void* at)->bool{return TryAcquireSRWLockShared(reinterpret_cast<PSRWLOCK>(at))!=0;};
        locks.releaseShared=[](void* at){ReleaseSRWLockShared(reinterpret_cast<PSRWLOCK>(at));};
#endif
        return mod::huntertar::readHunterSnapshot(*sampler,sampler->base,locks);}
    void Runtime::runHuntShow(const std::string& text,bool gameContext){
#ifdef COOP_RELEASE
        (void)text;(void)gameContext;note("HUNTSHOW refused: refused in a release build (lab only)\n");
#else
        std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
        if(w.size()<3||w.back()!=mod::runStamp())return;
        std::array<double,3> p{};const bool place=w.size()==6&&[&]{for(size_t i=0;i<3;++i){p[i]=std::atof(w[i+2].c_str());if(!std::isfinite(p[i]))return false;}return true;}();
        auto& lab=hunts.lab;if(!sampler||!gameContext||(!lab&&(w[1]!="at"||!place))){note("HUNTSHOW refused: no world, none there, or no place\n");return;}
        if(w[1]=="at"&&place){lab=mod::hunts::Said();lab->at=p;}
        else if(w[1]=="move"&&place)lab->at=p;
        else if(w[1]=="tar"&&w.size()==4)lab->dragged=w[2]=="1";
        else if(w[1]=="off")lab.reset();
#endif
    }
    // The others' hunts: made where their games say they are, held there, and given back when they are over. One is made at a time.
    void Runtime::tickHunts(uint64_t now){
        auto& h=hunts;if(!sampler)return;
        if(h.lab)h.others.hear(0,*h.lab,now);
        if(!h.others.size()&&h.up.empty())return;
        const auto anchor=anchorNow();if(!anchor.pose.available||!anchor.entity)return;
        if(h.world!=anchor.entity){if(!h.up.empty())note("HUNTS another world: those shown are gone with the old one\n");h.up.clear();h.world=anchor.entity;}
        if(!h.native){if(h.tried)return;h.tried=true;
            try{h.native=mod::hunts::native(*sampler);}catch(const std::exception& e){note((std::string("HUNTS unavailable: ")+e.what()+"\n").c_str());health.refuse("group_bt_hunts","the hands and the tar round another player do not show here (the game's code for them differs)",now);return;}}
        const auto snap=hunterSnapshot();if(!snap||snap->crowdList!=mod::huntertar::ListRead::Read)return;
        const auto name=[](uint64_t player){return player?"of player "+std::to_string(player):std::string("of the lab");};
        const auto due=h.others.due(anchor.pose.position,[&](uint64_t p){return h.up.count(p)>0;},now);
        for(auto i=h.up.begin();i!=h.up.end();){
            const auto* c=mod::hunts::mine(*snap,i->second.entity);const auto want=due.find(i->first);
            if(c&&want!=due.end()){i->second.seenAt=now;mod::hunts::hold(*sampler,*c,want->second.at,want->second.dragged,*h.native);++i;continue;}
            if(!c&&now<i->second.seenAt+3000){++i;continue;}   // not in the list yet
            if(c)h.native->end(i->second.entity);
            note(("HUNTS the one "+name(i->first)+(c?" is over\n":" is gone\n")).c_str());i=h.up.erase(i);}
        for(auto& [player,s]:due)if(!h.up.count(player)&&snap->resource&&now>=h.madeAt+500){
            h.madeAt=now;mod::hunts::Start a;for(size_t i=0;i<3;++i)a.at[i]=s.at[i];
            const uint64_t e=h.native->make(snap->manager,a);if(e){h.up[player]={e,now};
                // Held at once: at its first update it would end, as no gazer of this world hunts.
                const auto first=hunterSnapshot();const auto* c=first?mod::hunts::mine(*first,e):nullptr;if(c)mod::hunts::hold(*sampler,*c,s.at,s.dragged,*h.native);
                note(("HUNTS shows the one "+name(player)+" (entity "+mod::bosstrap::hexText(e)+(c?")\n":", not in the list yet: "+std::to_string(first?first->crowdCount:-1)+" there)\n")).c_str());
                if(!c&&first&&config.puppetProbe)for(auto& x:first->crowds)note(("HUNTS in the list: area "+mod::bosstrap::hexText(x.area)+" state "+std::to_string(x.state)+" target "+mod::bosstrap::hexText(x.target)+" class "+(x.classProven?"yes":"no")+" read "+(x.complete?"yes":"no")+"\n").c_str());}
            break;}
        if(config.puppetProbe&&now>=h.saidAt+1000){h.saidAt=now;for(auto& [player,u]:h.up)if(const auto* c=mod::hunts::mine(*snap,u.entity)){std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"HUNTSHOW "<<name(player)<<": state "<<unsigned(c->state)<<" hands "<<c->members
            <<" tar "<<unsigned(c->tarDoes)<<" radius "<<c->ownTar.radius<<" height "<<c->ownTar.height<<" at "<<c->ownTar.pos[0]<<" "<<c->ownTar.pos[1]<<" "<<c->ownTar.pos[2]<<" grab "<<snap->grab<<" crowds "<<snap->crowdCount<<" tars "<<snap->tarCount<<" own "<<(snap->activeArea?1:0)<<"\n";note(o.str().c_str());}}}
    void Runtime::runHunterTar(bool gameContext){
#ifdef COOP_RELEASE
        note("HUNTERTAR refused: refused in a release build (lab only)\n");return;
#endif
        if(!sampler){note("HUNTERTAR refused: no sampler\n");return;}
        if(!gameContext){note("HUNTERTAR refused: not on the game thread\n");return;}
        if(const auto why=mod::huntertar::verify(*sampler);!why.empty()){
            note(("HUNTERTAR refused: pinned code differs: "+why+"\n").c_str());return;}
        // The observer makes no writes. A future crowd target hold belongs to one world: clear it when the porter/world
        // changes instead of ever restoring an old target into a new world.
        const auto going=worldGoing();const auto anchor=anchorNow();
        const uint64_t world=(anchor.pose.available&&!going.first&&!going.second)?anchor.entity:0;
        if(world!=hunterHoldWorld){hunterHold.reset();hunterHoldWorld=world;}
        const auto snap=hunterSnapshot();
        if(!snap){note("HUNTERTAR refused: hunter manager unreadable or not pointer-like\n");return;}
        {std::ostringstream o;
         o<<"HUNTERTAR manager=0x"<<std::hex<<snap->manager<<std::dec
          <<" class="<<(snap->managerClassProven?"proven":"unknown")
          <<" hands="<<snap->hands<<" strength="<<snap->strength<<" level="<<snap->level
          <<" grab="<<snap->grab<<" activeArea=0x"<<std::hex<<snap->activeArea<<std::dec
          <<(snap->activeAreaKnown?"":" (unknown)")<<" gold="<<unsigned(snap->gold)<<"\n";
         note(o.str().c_str());}
        note(("HUNTERTAR tars "+std::string(mod::huntertar::listReadName(snap->tarList))+
              " count="+std::to_string(snap->tarCount)+" read="+std::to_string(snap->tars.size())+"\n").c_str());
        for(size_t i=0;i<snap->tars.size();++i){const auto& t=snap->tars[i];std::ostringstream r;
            r<<"HUNTERTAR tar "<<i<<" pos="<<std::fixed<<std::setprecision(2)<<t.pos[0]<<","<<t.pos[1]<<","<<t.pos[2]
             <<" radius="<<t.radius<<" height="<<t.height<<"\n";note(r.str().c_str());}
        note(("HUNTERTAR crowds "+std::string(mod::huntertar::listReadName(snap->crowdList))+
              " count="+std::to_string(snap->crowdCount)+" read="+std::to_string(snap->crowds.size())+"\n").c_str());
        for(size_t i=0;i<snap->crowds.size();++i){const auto& c=snap->crowds[i];std::ostringstream r;
            r<<"HUNTERTAR crowd "<<i<<" comp=0x"<<std::hex<<c.comp<<" vtable=0x"<<c.vtable<<std::dec
             <<" class="<<(c.classProven?"proven":"unknown")<<" local="<<(c.local?1:0)
             <<(c.localKnown?"":" (unknown)")<<" complete="<<(c.complete?1:0)<<" target=0x"<<std::hex<<c.target
             <<std::dec<<" actorbits="<<(c.targetHasActorBits?1:0)<<" noactor="<<(c.targetIsNoActor?1:0)<<" kind="<<unsigned(c.kind)
             <<" kindname="<<mod::huntertar::crowdKindName(c.kind)<<" state="<<unsigned(c.state)
             <<" flag="<<unsigned(c.flag)<<" members="<<c.members<<" centre="<<std::fixed<<std::setprecision(2)
             <<c.centre[0]<<","<<c.centre[1]<<","<<c.centre[2]<<" radius="<<c.radius
             <<" tarpos="<<c.ownTar.pos[0]<<","<<c.ownTar.pos[1]<<","<<c.ownTar.pos[2]
             <<" tarradius="<<c.ownTar.radius<<" tarheight="<<c.ownTar.height<<"\n";note(r.str().c_str());}
        if(snap->gazerKnown){std::ostringstream g;
            g<<"HUNTERTAR gazer manager=0x"<<std::hex<<snap->gazerManager<<std::dec<<" voidout=0x"
             <<std::hex<<snap->voidoutResource<<std::dec<<" concentration="<<snap->concentration<<"\n";note(g.str().c_str());}
        else note("HUNTERTAR gazer manager/fields unknown\n");
        for(const auto& u:snap->unknown)note(("HUNTERTAR unknown: "+u+"\n").c_str());
    }

    // "bossstrike": a job's titan, whose life is on a component of its own.
    bool Runtime::jobTitanHit(mod::bossmirror::Glue& g,float amount,std::string& said){
        for(const auto& a:mod::bossstate::read(censusNow().units(*sampler),anchorNow().entity).actors)if(a.kind==3&&a.life){
            mod::storyboss::Part p;p.address=a.lifeAddress;p.percent=a.life->current/a.life->full*100.f;p.catcherType=3;p.titanDamage=a.component;p.titanEntity=a.entity;
            const bool ok=g.titanStrike(p,anchorNow().entity,amount,false);said+=std::string(ok?"delivered ":"not delivered ")+std::to_string(int(amount))+" to the job's titan, life "+std::to_string(int(a.life->current))+" of "+std::to_string(int(a.life->full));return ok;}
        return false;}
    void Runtime::runLabLine(bool gameContext,uint64_t now){
        using mod::labverbs::Lab;
        auto text=takeCommand(cargoCommand,"cargo");
#ifndef COOP_RELEASE
        // The feature module's loader and the module see the line first (featOffer); a line they take reaches
        // no other handler. Here, between two module calls, is the reload's safe point on the game thread.
        if(featOffer(text))text.clear();
#endif
        auto anchor=anchorNow();
        for(const Lab lab:mod::labverbs::route(text)){
            switch(lab){
                case Lab::PerfRate:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfrate"))perfRate=uint8_t(std::min<uint32_t>(*v,9));
                    break;}
                case Lab::PerfShadow:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfshadow"))perfShadow=uint8_t(std::min<uint32_t>(*v,9));
                    break;}
                case Lab::PerfHide:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfhide"))perfHideMetres=double(*v);
                    break;}
                case Lab::PerfFar:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perffar"))perfFarMetres=double(*v);
                    break;}
                case Lab::RepTrace:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"reptrace"))reptraceWanted=*v!=0;
                    break;}
                case Lab::Replay:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replay")){
                    if(!replayCallsUsable())note("REPLAY unavailable: the functions differ\n");
                    else{replayWatch=true;
#ifdef _WIN32
                        uint64_t s=0;
                        mod::ordergate::Bypass own;if(*v&&sampler->read(sampler->base+mod::game::DSMissionSystem::Slot,&s,8)&&s){reinterpret_cast<void(*)(uint64_t,uint64_t,bool,bool)>(sampler->base+0x33b80a0)(s,uint64_t(*v),false,false);note(("REPLAY asked the game to start mission "+std::to_string(*v)+"\n").c_str());}
#endif
                        note("REPLAY watching\n");}}
                    break;}
                case Lab::ReplayLog:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaylog")){
                    replayLog=*v!=0;replayWatch=replayWatch||replayLog;
                    if(replayLog&&!mod::replayhooks::installed()){try{mod::replayhooks::install(*sampler);note("REPLAYLOG hooks on\n");}catch(const std::exception& e){note((std::string("REPLAYLOG unavailable: ")+e.what()+"\n").c_str());}}}
                    break;}
                case Lab::RecProbe:{
                if(auto rp=mod::recprobe::parse(text,mod::runStamp())){
                    // Lab: one cargo record read, or one field written and read back (recprobe.h; the case ledger's live
                    // checks, research/cargo-identity-re.md). Only a record in use (+28 set) of the manager this build knows.
                    uint64_t manager=0,vtable=0,item=0;uint8_t rec[mod::recprobe::RecordSize]{};
                    auto readRec=[&]{return mod::cargo::readRecordField(*sampler,manager,rp->index,0,rec,sizeof rec);};
                    if(!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)
                        note("CARGO rec: no cargo manager\n");
                    else if(!readRec())note("CARGO rec: unreadable\n");
                    else{
                        std::memcpy(&item,rec+mod::game::DSBaggage2::Item,8);
                        if(rp->move){
                            // The game's own placing call keeps the record and its entity together (a written +38 snaps back).
                            if(!item||rec[mod::game::DSBaggage2::Where]!=1||!cargoPlace)note("CARGO move: not a case lying in the world, or no place call\n");
                            else{mod::puppet::Transform t;for(int k=0;k<3;++k)t.position[k]=rp->at[k];std::memcpy(t.rotation.data(),rec+mod::game::DSBaggage2::Rotation,36);
                                cargoPlace(manager+mod::game::DSBaggage2Manager::Records+uint64_t(mod::recprobe::RecordSize)*rp->index,t);note("CARGO move done\n");readRec();}}
                        else if(rp->write&&!item)note("CARGO field: record not in use, nothing written\n");
                        else if(rp->write){
#ifdef _WIN32
                            auto* field=reinterpret_cast<uint8_t*>(manager+mod::game::DSBaggage2Manager::Records+uint64_t(mod::recprobe::RecordSize)*rp->index+rp->offset);
                            switch(rp->type){
                                case mod::recprobe::Type::U8:{uint8_t v=uint8_t(rp->value);std::memcpy(field,&v,1);break;}
                                case mod::recprobe::Type::U32:{uint32_t v=uint32_t(rp->value);std::memcpy(field,&v,4);break;}
                                case mod::recprobe::Type::U64:{std::memcpy(field,&rp->value,8);break;}
                                case mod::recprobe::Type::F32:{std::memcpy(field,&rp->real,4);break;}}
                            std::ostringstream o;o<<"CARGO field "<<rp->index<<" +0x"<<std::hex<<rp->offset<<std::dec<<" written\n";note(o.str().c_str());
#else
                            note("CARGO field: writes need the game\n");
#endif
                            readRec();}
                        uint32_t amount=0;int64_t itemAmount=item&&sampler->read(item+mod::game::DSGameBaggageListItem::Amount,&amount,4)?int64_t(amount):-1;
                        uint32_t own=0;int64_t itemHash=item&&sampler->read(item+mod::game::DSGameBaggageListItem::NameCode,&own,4)?int64_t(own):-1;
                        note(mod::recprobe::dump(rec,rp->index,itemAmount,itemHash).c_str());}
                }
                    break;}
                case Lab::WorldCargo:{
                if(const auto wc=mod::worldlab::parse(text,mod::runStamp()))runWorldLab(*wc,gameContext);   // lab: shared world cargo readers (worldlab.h)
                    break;}
                case Lab::RoomExit:{
                if(auto exit=mod::roomexit::parse(text,mod::runStamp()))requestRoomExit(gameContext,*exit);
                    break;}
                case Lab::StorySmall:{runStorySmallLab(text,gameContext);break;}
                case Lab::PrivateRoom:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"privateroom")){replayWatch=true;
                    // Live bd4 and bd7: the exit (game-flow event 0x303767f9 sent directly) was followed by a fault in an
                    // entity update reading *(*(image+0x7be7980)+0x207c8)+0x28 (null) at 0x27ea61c and a hung main thread,
                    // also from a settled room. The game's own exit posts {0x52015c68, 0x303767f9} to the mission system
                    // (0x33bac50(*(S+0x60), ...), 0x33e60bc / 0x33e662c) after its own player-state steps. So 0 is refused;
                    // 2 asks the old direct exit anyway (lab, known to crash).
                    if(*v==1)requestPrivateRoom(true);
                    else if(*v==2)requestPrivateRoom(false);
                    else note("REPLAY private room exit refused: the direct exit crashed the game (bd4, bd7); privateroom 2 forces it (lab)\n");}
                    break;}
                case Lab::ReplayCode:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"replaycode")){
                    // CODE (0x1f + row; ranking 0x24..0x2b), plus 256 for the game's flag call first (writeReplayCode).
                    replayWatch=true;const int32_t code=int32_t(*v&0xff);
                    note(writeReplayCode(code,(*v&0x100)!=0)?("REPLAY code "+std::to_string(code)+" written to the private room's blackboard\n").c_str():"REPLAY code not written: not in the private room, or the flag call's function differs\n");}
                    break;}
                case Lab::ArenaPlan:{
                if(auto boss=mod::arenaplan::parse(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenaplan::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenaplan::inspect(*sampler,*boss,g,mod::arenaplan::native(sampler->base),
                        [this](const std::string& row){note(row.c_str());});}
                    break;}
                case Lab::MuleAt:{
                if(auto c=mod::muleat::parse(text,mod::runStamp()))runMuleAt(*c,gameContext);
                    break;}
                case Lab::ArenaLoad:{
                if(auto c=mod::arenaload::parse(text,mod::runStamp()))runArenaLoad(*c,gameContext);
                    break;}
                case Lab::HumanLoad:{
                if(auto c=mod::humanload::parse(text,mod::runStamp()))runHumanLoad(*c,gameContext);
                    break;}
                case Lab::BossApi:{
                if(auto c=mod::bossapi::parse(text,mod::runStamp()))runBossLine(*c);
                    break;}
                case Lab::SpawnFront:{
                if(auto c=spawnFront.parse(text,mod::runStamp()))runSpawnLine(*c);
                    break;}
                case Lab::MState:{
                if(auto a=mod::mstate::parseState(text,mod::runStamp()))runMState(*a);
                    break;}
                case Lab::MReset:{
                if(auto t=mod::mstate::parseReset(text,mod::runStamp()))runMReset(*t);
                    break;}
                case Lab::SpawnMembers:{
                if(auto m=mod::mstate::parseMembers(text,mod::runStamp()))runSpawnMembers(*m);
                    break;}
                case Lab::Authority:{
                if(auto au=mod::authority::parse(text,mod::runStamp())){
                    if(au->muteS>=0){labMuteUntil=au->muteS?mod::nowMs()+uint64_t(au->muteS)*1000:0;
                        note(au->muteS?("AUTHORITY mute: nothing is sent to the relay for "+std::to_string(au->muteS)+" s (lab)\n").c_str():"AUTHORITY mute ended (lab)\n");}
                    else if(au->able)runAble(*au);
#ifndef MOD_FAKE_NETWORK
                    else runAuthority(*au);
#endif
                }
                    break;}
                case Lab::WorldMules:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"worldmules"))runWorldMules();
                    break;}
                case Lab::WorldBts:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"worldbts"))runWorldBts();
                else if(!mod::runStamp().empty()&&text.rfind("gazerhp ",0)==0&&text.find(mod::runStamp())!=std::string::npos)runGazerHp(text);
                    break;}
                case Lab::EnemyHit:{
                if(auto eh=mod::enemyhit::parse(text,mod::runStamp())){queueLabHit(*eh);note("ENEMYHIT lab hit queued for the next tick\n");}
                    break;}
                case Lab::MuleEngage:{
                if(auto me=mod::muleengage::parse(text,mod::runStamp())){queueLabEngage(*me);note("MULEENGAGE lab line queued for the next tick\n");}
                    break;}
                case Lab::MuleHit:{
                if(!mod::runStamp().empty()&&text.rfind("mulehit stats ",0)==0&&text.find(mod::runStamp())!=std::string::npos)runMuleStats();
                else if(!mod::runStamp().empty()&&text.rfind("mulehit replay ",0)==0&&text.find(mod::runStamp())!=std::string::npos)runMuleReplay(text);
                    break;}
                case Lab::PorterState:{
                if(mod::mstate::parsePorter(text,mod::runStamp()))runPorterState();
                    break;}
                case Lab::StructState:{
                if(auto a=mod::tarstructs::parse(text,mod::runStamp()))runStructState(*a);
                    break;}
                case Lab::KillGroup:{
                if(auto k=mod::labreads::parseKill(text,mod::runStamp()))runKillGroup(*k);
                    break;}
                case Lab::LifeState:{
                if(auto k=mod::labreads::parseLife(text,mod::runStamp()))runLifeState(*k);
                    break;}
                case Lab::EnemyAnim:{
                runEnemyAnimLab(text);   // enemyanim write|pose|dump|camera
                    break;}
                case Lab::LastRun:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"lastrun"))runLastRun();
                    break;}
                case Lab::JobDoc:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"jobdoc"))runJobDoc();
                    break;}
                case Lab::BoardState:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"boardstate"))runBoardState();
                    break;}
                case Lab::MemState:{
                if(auto m=mod::labreads::parseMem(text,mod::runStamp()))runMemState(*m);
                    break;}
                case Lab::PeekQ:{
                {const std::string stamp=mod::runStamp();const std::string head="peekq ";   // lab, read only: N qwords at an absolute address
                 if(config.puppetProbe&&!cargoCommand.empty()&&sampler&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    std::istringstream in(text.substr(head.size()));std::string a;unsigned n=0;uint64_t at=0;
                    if(in>>a>>n&&n&&n<=32&&(at=std::strtoull(a.c_str(),nullptr,16))&&at<0x800000000000ULL){std::ostringstream o;o<<"PEEKQ "<<a;
                        for(unsigned i=0;i<n;++i){uint64_t v=0;if(!sampler->read(at+8*i,&v,8)){o<<" ?";continue;}o<<" "<<std::hex<<v;
                            uint32_t d=0;if(v>0x10000&&v<0x800000000000ULL&&sampler->read(v,&d,4))o<<"("<<std::dec<<d<<")"<<std::hex;}
                        o<<"\n";note(o.str().c_str());}else note("PEEKQ usage: peekq HEXADDR N(1..32)\n");}}
                    break;}
                case Lab::AnimSet:{
                {const std::string stamp=mod::runStamp();const std::string head="animset ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    std::istringstream in(text.substr(head.size()));std::string nm,k;float v=0;
                    if(in>>nm>>k>>v&&(k=="b"||k=="f"))runAnimSet(nm,k[0],v,gameContext);else note("ANIMSET usage: animset NAME b|f VALUE\n");}}
                    break;}
                case Lab::BtProbe:{
                {const std::string stamp=mod::runStamp();const std::string head="btprobe ";   // lab: the BT probe (btprobe.h)
                 if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("BTPROBE refused: needs puppet_probe (the lab's command files)\n");
                    else if(const auto c=mod::btprobe::parse(text,stamp))runBtProbe(*c,gameContext);
                    else note("BTPROBE usage: list | watch ID SECONDS | sleep ID | wake ID | pause ID on [actor]|off | place ID X Y Z [YAW] | hold ID | pose ID on [bend J]|off | copy SRC DST | off (each then the stamp)\n");}}
                    break;}
                case Lab::Prompt:{
                {const std::string stamp=mod::runStamp();const std::string head="prompt ";   // lab: the game's own interaction prompt (promptlab.h)
                 if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("PROMPT refused: needs puppet_probe (the lab's command files)\n");
                    else if(const auto c=mod::promptlab::parse(text,stamp))runPromptLab(*c,gameContext);
                    else note((std::string("PROMPT usage: ")+mod::promptlab::usage()+"\n").c_str());}}
                    break;}
                case Lab::UiProbe:{
                {const std::string stamp=mod::runStamp();const std::string head="uiprobe ";   // lab: native UI channels (uiprobe.h; not in the player build)
                 if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
#ifdef COOP_RELEASE
                    note("UIPROBE refused: refused in a release build (lab only)\n");
#else
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("UIPROBE refused: needs puppet_probe (the lab's command files)\n");
                    else if(const auto c=mod::uiprobe::parse(text,stamp))runUiProbe(*c,gameContext);
                    else note((std::string("UIPROBE usage: ")+mod::uiprobe::usage()+"\n").c_str());
#endif
                    }}
                    break;}
                case Lab::AnimCopy:{
                {const std::string stamp=mod::runStamp();const std::string head="animcopy ";
                 if(config.puppetProbe&&!cargoCommand.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos)runAnimCopy(text.substr(head.size()),gameContext);}
                    break;}
                case Lab::AnimVars:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"animvars")){
                    if(config.puppetProbe&&!cargoCommand.empty())runAnimVars();else note("ANIMVARS refused: needs puppet_probe (the lab's command files)\n");}
                    break;}
                case Lab::WriteWatch:{
                if(auto c=mod::writewatch::parse(text,mod::runStamp()))runWriteWatch(*c);
                    break;}
                case Lab::TrapLife:{
                if(auto t=mod::spawnreg::parseTrapLife(text,mod::runStamp())){if(config.puppetProbe&&!cargoCommand.empty())runTrapLife(*t);}
                    break;}
                case Lab::SpawnLab:{
                if(const auto mode=mod::spawnreg::parseSpawnMode(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNMODE refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnModeLab=*mode;note(*mode?"SPAWNMODE asked on: every kind's files load now (as the Strandbox opening does)\n":"SPAWNMODE asked off\n");
#ifndef MOD_FAKE_NETWORK
                        if(sampler&&gameContext)tickSpawnMode(mod::nowMs());
#endif
                    }}
                else if(const auto points=mod::groundz::parse(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("GROUNDZ refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext)note("GROUNDZ refused: not on the game thread\n");
                    else for(const auto& q:*points){const auto g=groundUnder(q[0],q[1],std::isnan(q[2])?std::nullopt:std::optional<double>(q[2]));
                        std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"GROUNDZ "<<q[0]<<" "<<q[1]<<" ";
                        if(g.found||!std::isnan(q[2]))o<<g.z;else o<<"none";o<<" "<<g.source<<"\n";note(o.str().c_str());}}
                else if(const auto rays=mod::groundz::parseRay(text,mod::runStamp())){
                    // Any ray through the physics query (groundz.h): the hit nearest its start, its layer and kind.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("RAY refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext)note("RAY refused: not on the game thread\n");
                    else if(const auto cast=this->rays();!cast)note("RAY refused: the physics query is unavailable (the mod log says why)\n");
                    else{std::string out;for(size_t i=0;i<rays->size();++i){const auto& r=(*rays)[i];out+=mod::groundz::rayRow(i,r,cast(r.from,r.to,r.layer))+"\n";}
                        out+="RAY end "+std::to_string(rays->size())+"\n";note(out.c_str());}}
                else if(const auto spots=mod::spotcheck::parse(text,mod::runStamp())){
                    // Is a point standable (spotcheck.h): its verdict and where the spawn paths would put it.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPOTCHECK refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext)note("SPOTCHECK refused: not on the game thread\n");
                    else if(const auto cast=this->rays();!cast)note("SPOTCHECK refused: the physics query is unavailable (the mod log says why)\n");
                    else{std::string out;for(const auto& q:*spots)out+=mod::spotcheck::row(q,mod::spotcheck::nudge(cast,q,mod::spotcheck::SpotLayer))+"\n";
                        out+="SPOTCHECK end "+std::to_string(spots->size())+"\n";note(out.c_str());}}
                else if(const auto kinds=mod::spawnreg::parsePreload(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SPAWNPRELOAD refused: needs puppet_probe (the lab's command files)\n");
                    else{spawnRegSetup();const uint64_t t=mod::nowMs();
                        for(const auto& kind:*kinds){
                            if(const auto b=mod::bossapi::kindNamed(kind)){bossFront.preload(*b,t);note(("SPAWNPRELOAD "+kind+": its arena loads now, kept "+std::to_string(mod::bossapi::PreloadMs/60000)+" min\n").c_str());}
                            else if(spawnFront.preload(kind,t))note(("SPAWNPRELOAD "+kind+": its files load now, kept "+std::to_string(mod::spawnreg::PreloadMs/60000)+" min\n").c_str());
                            else note(("SPAWNPRELOAD "+kind+": nothing to load ahead ("+(mod::spawnreg::status(kind).empty()?std::string("resident, or placed by its own stream"):mod::spawnreg::status(kind))+")\n").c_str());}}}
                else if(const auto ws=mod::spawnreg::parseWalkStart(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("WALKSTART refused: needs puppet_probe (the lab's command files)\n");
                    else{walkStart=*ws;note(*ws?"WALKSTART on: a walking member that stands is switched onto its group's path to start a walk; put there after 15 s or beyond 60 m\n"
                                             :"WALKSTART off: a walking member that stands is put there after 3 s beyond 6 m, or beyond 25 m at once\n");}}
                else if(const auto fog=mod::spawnreg::parseSceneFog(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("SCENEFOG refused: needs puppet_probe (the lab's command files)\n");
                    else{sceneFogLab=*fog;sceneFog.want(*fog);placedSpheresAt=0;
                        note(*fog?"SCENEFOG off: each placed fight's parameter gets IsDisableWeatherControl (+0xb7) while it fights: its own rain is not renewed\n"
                                 :"SCENEFOG on: the placed fights' parameters get their own weather back\n");}}
                else if(mod::spawnreg::parseHuntNear(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HUNTNEAR refused: needs puppet_probe (the lab's command files)\n");
                    else if(sampler&&cache.available){auto g=btAreasGate(gameContext);
                        const mod::btareas::Vec3 porter{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // presence axes to the game's
                        mod::btareas::huntNear(*sampler,porter,g,[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);},
                            [this](const std::string& row){note(row.c_str());});}}
                    break;}
                case Lab::HandsWatch:{
                if(auto v=mod::spawnreg::parseHandsWatch(text,mod::runStamp())){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HANDSWATCH refused: needs puppet_probe (the lab's command files)\n");
                    else{handsWatchOn=*v;handsWatchLog=0;handsWatchState.clear();handsWatchH.reset();handsWatchCrowd.reset();handsWatchGazer=0;handsWatchGazerBytes.reset();
                        note(*v?"HANDSWATCH on: the hunter manager, its crowd and the BT state logged on change, twice a second\n":"HANDSWATCH off\n");}}
                    break;}
                case Lab::HunterTar:{
                if(mod::labreads::parseWord(text,mod::runStamp(),"huntertar")){
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("HUNTERTAR refused: needs puppet_probe (the lab's command files)\n");
                    else runHunterTar(gameContext);}
                    break;}
                case Lab::HuntShow:{runHuntShow(text,gameContext);break;}
                case Lab::VehicleTackle:{
                runVehicleTackle(text,gameContext,now);
                    break;}
                case Lab::TimerStart:{
                const std::string stamp=mod::runStamp();const std::string head="timerstart ";
                if(!stamp.empty()&&text.rfind(head,0)==0&&text.find(stamp)!=std::string::npos){
#ifdef COOP_RELEASE
                    note("TIMERSTART refused: refused in a release build (lab only)\n");
#else
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("TIMERSTART refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext||!sampler)note("TIMERSTART refused: not on the game thread\n");
                    else{
                        const auto ask=mod::ordertimers::parseStart(text,stamp);
                        if(!ask.ok)note("TIMERSTART usage: timerstart MISSION TIMER (each then the stamp)\n");
                        else{
                            const auto found=mod::ordertimers::find(*sampler,ask.mission,ask.id);
                            if(!found.ok)note(("TIMERSTART refused: "+found.why+"\n").c_str());
                            else if(auto why=mod::ordertimers::startWhy(*sampler,found.timer.address,found.timer);!why.empty())
                                note(("TIMERSTART refused: "+why+"\n").c_str());
                            else if(!mod::ordertimers::start(*sampler,found.timer.address))
                                note("TIMERSTART refused: the game's Start could not be called\n");
                            else{
                                std::ostringstream o;o<<"TIMERSTART called the game's Start (vtable +0x8) on mission "<<ask.mission
                                                      <<" timer "<<ask.id<<", state "<<found.timer.state<<"; the per-timer update starts it\n";
                                note(o.str().c_str());}
                        }
                    }
#endif
                }
                    break;}
                case Lab::ArenaKinds:{
                if(auto p=mod::arenakinds::parseProbe(text,mod::runStamp())){
                    const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    const mod::arenakinds::Gate g{config.puppetProbe&&!cargoCommand.empty(),gameContext,
                        cache.available&&u.flagsKnown&&!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)))};
                    mod::arenakinds::probe(*sampler,*p,g,[this](const std::string& row){note(row.c_str());});}
                    break;}
                case Lab::MultiBoss:{
                if(auto r=mod::multiboss::parse(text,mod::runStamp()))runMultiboss(*r,gameContext);
                    break;}
                case Lab::BossState:{
                if(auto c=mod::bossstate::parse(text,mod::runStamp()))runBossState(*c,gameContext);
                    break;}
                case Lab::UnitCensus:{
                if(auto c=mod::unitcensus::parse(text,mod::runStamp()))runUnitCensus(*c,gameContext);
                    break;}
                case Lab::ShotTest:{   // shotat WEAPON*1000+ROUNDS: so many rounds of that weapon as if fired at the nearest foe of a shoot-out (shothit.h); 500 more: a metre and a half beside
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"shotat")){if(config.puppetProbe)shotTest(unsigned(*v));}
                break;}
                case Lab::WarShellTest:{
                // warshelltest H: a test war shell falls from H m (0: 30 m) above a point 3 m beside this porter to it in 3 s and bursts
                // there, received as another player's (war_shells_draw draws it: the carrier and the shell's own effects).
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"warshelltest")){
                    if(!config.puppetProbe||!config.warShellsDraw||!config.shotSync){note("WARSHELLS test shell refused: needs puppet_probe, shot_sync and war_shells_draw\n");break;}
                    if(!anchor.entity||!anchor.pose.available){note("WARSHELLS test shell refused: the porter is not read\n");break;}
                    auto& w=shotsState->warTest;const double h=*v?std::min<double>(*v,200.0):30.0;
                    w=Runtime::ShotsState::WarTest{true,mod::nowMs(),3000,{},{},uint16_t(w.id==0xffff?1:w.id+1),0,0};
                    for(int k=0;k<3;++k){w.from[k]=anchor.pose.position[k];w.to[k]=anchor.pose.position[k];}
                    w.from[0]+=3;w.to[0]+=3;w.from[2]+=h;w.to[2]+=0.3;
                    std::ostringstream o;o<<"WARSHELLS test shell "<<w.id<<" from "<<w.from[0]<<","<<w.from[1]<<","<<w.from[2]<<" to "<<w.to[0]<<","<<w.to[1]<<","<<w.to[2]<<" in 3000 ms\n";note(o.str().c_str());}
                    break;}
                case Lab::Godmode:{
                if(auto v=mod::godmode::parse(text,mod::runStamp()))runGodmode(*v,gameContext);
                    break;}
                case Lab::HiggsWatch:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"higgswatch")){   // higgswatch S: each owned Higgs every 10 s for S seconds (0: once)
                    if(config.puppetProbe&&!cargoCommand.empty()){note(mod::spawners::higgsWatch(*sampler,sampler->base,higgsMade).c_str());
                        higgsWatchUntil=*v?mod::nowMs()+uint64_t(*v)*1000:0;higgsWatchNext=mod::nowMs()+10000;}}
                    break;}
                case Lab::BossLife:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"bosslife")){bossLifeSurvey=*v!=0;note(bossLifeSurvey?"BOSSLIFE survey on\n":"BOSSLIFE survey off\n");}
                    break;}
                case Lab::StoryBossHit:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"storybosshit");v&&*v>100&&*v<=200){
                    // "storybosshit 100+N": takes N percent off the story boss as group_bosses reads it (the titan, Higgs with
                    // group_boss_higgs), through the writer the sharing uses: the lab hit the catcher command cannot give.
                    mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
                    humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
                    auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    auto l=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                    std::string row="STORYBOSS test: ";
                    // As the sharing: never during a load, a Game Over or a cutscene (the boss's memory may be going).
                    if(!cache.available||cache.gated)row+="refused: not in play (a load, a Game Over or a cutscene)";
                    else if(l.understood&&!l.parts.empty()){
                        const float before=l.parts[0].percent,next=std::max(before-float(*v-100),mod::storyboss::Floor);
                        if(!(next<before))row+=std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: at the floor, nothing written";
                        else try{mod::storyboss::nativeHurt(*sampler)(l.parts[0],next);
                            // The writer re-reads and may refuse: only a life that changed is a hit.
                            auto after=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                            const float now=after.understood&&!after.parts.empty()?after.parts[0].percent:before;
                            row+=now<before?std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" % hurt by "+std::to_string(*v-100)+", now "+std::to_string(now)+" %"
                                           :std::string(mod::storyboss::kindName(l.kind))+" at "+std::to_string(before)+" %: the writer refused (life unchanged)";}
                        catch(const std::exception& e){row+=std::string("no writer: ")+e.what();}
                    }else row+="no understood story boss ("+l.refusalReason+")";
                    note((row+"\n").c_str());
                }
                // "bossstrike AMOUNT [finish]": one hit of that life damage (at most 500) on this game's own Cliff, Higgs, story catcher or BT-area fight's catcher through the game's hit path
                // (the boss copy's lab check: a frozen copy's applier captures it, a live boss takes it as a weapon's). "finish" makes a Higgs hit
                // his phase-2 kind-6 finish (the applier entry marked kind 6: on a frozen copy it is captured as a finish and relayed, on a live
                // Higgs his own game ends him; refused on anything else).
                {
                std::string bt=text;bool finish=false;
                if(auto at=bt.find(" finish");at!=std::string::npos){finish=true;bt.erase(at,7);}
                if(auto v=mod::puppet::parseCargoCommand(bt,mod::runStamp(),"bossstrike")){
                    mod::storyboss::Settings humans;humans.higgs=config.groupBossHiggs;humans.cliff=config.groupBossCliff;
                    humans.higgsUnitRva=config.groupBossHiggsUnitRva;humans.cliffUnitRva=config.groupBossCliffUnitRva;
                    auto u=mod::ui::read(*sampler,sampler->base,cache.available);
                    auto l=mod::storyboss::readLocal(*sampler,sampler->base,{0,0,0},0,true,false,replayFact()==1,u.flags,u.flagsKnown,true,humans);
                    std::string row="BOSSMIRROR strike: ";
                    auto* g=bossGlueGet();
                    if(!cache.available||cache.gated)row+="refused: not in play";
                    else if(!g)row+="refused: the hit path is not available";
                    else if(l.understood&&l.kind==ds::broadcast::StoryBossCatcher&&l.parts.size()==1&&l.parts[0].address){
                        // The story catcher (this game's own, a visitor's asleep copy included): one hit of the finishing attack.
                        const uint64_t e=g->catcherEntity(l.parts[0].address);
                        const bool ok=e&&g->strike(e,mod::damageapply::FinishAttack,float(std::min<uint32_t>(*v,500)));
                        row+=std::string(ok?"delivered ":"not delivered ")+std::to_string(std::min<uint32_t>(*v,500))+" to the story catcher"+(g->catcherCopy()&&g->catcherCopy()->asleep()?" (an asleep copy)":"");
                    }
                    else if(l.understood&&l.kind==ds::broadcast::StoryBossTitan){
                        const auto part=std::find_if(l.parts.begin(),l.parts.end(),[](const auto& p){return p.titanDamage!=0;});
                        const auto amount=std::min<uint32_t>(*v,500);
                        const bool ok=cache.available&&!cache.gated&&part!=l.parts.end()&&g->titanStrike(*part,anchorNow().entity,float(amount),false);
                        row+=std::string(ok?"delivered ":"not delivered ")+std::to_string(amount)+" to the BT Titan"
                            +(g->catcherCopy()&&g->catcherCopy()->asleep()?" (an asleep copy)":"");
                    }
                    else if(l.understood&&l.kind==ds::broadcast::StoryBossWhale){
                        // The whale's own part (not a hunter it called; a visitor's asleep copy included): the same hit.
                        const uint64_t e=g->giantEntity(l);
                        const bool ok=e&&g->strike(e,mod::damageapply::FinishAttack,float(std::min<uint32_t>(*v,500)));
                        row+=std::string(ok?"delivered ":"not delivered ")+std::to_string(std::min<uint32_t>(*v,500))+" to the "+mod::storyboss::kindName(l.kind)
                            +(e?"":" (its body not found)")+(g->catcherCopy()&&g->catcherCopy()->asleep()?" (an asleep copy)":"");
                    }
                    else if(fights&&fights->role()!=mod::fights::Role::None&&!l.understood){
                        // A BT-area fight's catcher (the owner's, or a visitor's shown copy, asleep or not): the first one read.
                        const auto cs=mod::bts::readCatchers(*sampler,sampler->base);
                        const uint64_t e=cs.empty()?0:g->catcherEntity(cs[0].life);const float amount=float(std::min<uint32_t>(*v,500));
                        bool ok=e&&g->strike(e,mod::damageapply::FinishAttack,amount);
                        ok|=jobTitanHit(*g,amount,row);
                        row+=std::string(ok?"delivered ":"not delivered ")+std::to_string(std::min<uint32_t>(*v,500))+" to the fight's catcher"+(g->fightCopiesAsleep()?" (an asleep copy)":"");
                    }
                    else if(!l.understood&&jobTitanHit(*g,float(std::min<uint32_t>(*v,500)),row)){}
                    else if(finish&&!l.understood)row+="refused: the kind-6 finish is Higgs's phase-2 finish only";
                    else if(!l.understood||l.parts.empty()||!l.parts[0].humanEntity)row+="no human story boss here ("+l.refusalReason+")";
                    else{
                        const auto k=l.kind==ds::broadcast::StoryBossHiggs?mod::bossmirror::Kind::Higgs:mod::bossmirror::Kind::Cliff;
                        const bool asFinish=finish&&k==mod::bossmirror::Kind::Higgs;
                        if(finish&&!asFinish)row+="refused: the kind-6 finish is Higgs's phase-2 finish only";
                        else{
                            const bool ok=g->strikeHuman(l.parts[0],float(std::min<uint32_t>(*v,500)),asFinish);
                            row+=std::string(ok?"delivered ":"not delivered ")+std::to_string(std::min<uint32_t>(*v,500))+" to "+mod::storyboss::kindName(l.kind)
                                +(asFinish?" as the phase-2 finish (kind 6)":"");
                        }
                    }
                    note((row+"\n").c_str());
                }
                }
                // "bossapplier": the last applier entry the detours saw on a boss that is not a watched copy (read only): the
                // attack, its raw life damage, the detour's output, the armed target and the entry count. A live acceptance
                // uses it to prove the known attack's damage and the configured applier scale rather than inferring them.
                if(mod::labreads::parseWord(text,mod::runStamp(),"bossapplier")){
                    const auto r=mod::bossmirror::hook::lastApplier();
                    if(!r.valid)note("BOSSAPPLIER none: the applier detours have not seen a hit\n");
                    else{
                        std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"BOSSAPPLIER "<<mod::bossmirror::profile(r.kind).name
                            <<" attack 0x"<<std::hex<<unsigned(r.attack)<<std::dec<<" raw "<<r.raw<<" out "<<r.out<<" factor "<<r.factor
                            <<" target "<<(r.targetMatch?"matched":"unarmed")<<" "<<(r.scaled?"scaled":"unchanged")<<" calls "<<r.calls<<(r.finish?" finish":"")<<"\n";
                        note(o.str().c_str());
                    }
                }
                    break;}
                case Lab::PerfMinLod:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfminlod"))perfMinLod=std::min<uint32_t>(*v,99);
                    break;}
                case Lab::PerfPbd:{
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"perfpbd"))perfPbd=std::min<uint32_t>(*v,999);
                    break;}
                case Lab::Give:{
                if(auto give=mod::puppet::parseCargoCommand(text,mod::runStamp(),"give");give&&cargoGive){cargoGive(*give);note(("CARGO give id="+std::to_string(*give)+"\n").c_str());}
                    break;}
                case Lab::Hand:{
                if(auto hand=mod::puppet::parseCargoCommand(text,mod::runStamp(),"hand");hand&&(*hand==6||*hand==7)&&anchor.entity) {
                    // Lab: the top case of the porter's back into a hand slot (6 left, 7 right) with the game's own calls,
                    // as its hand-to-carrier move does (27eb050): remove 2c50150(carrier, record, 0x4f, 1, 0), insert
                    // 2c7dbd0(carrier, slot, record, 2, 1). The case stays only while the player grips (both mouse buttons).
#ifdef _WIN32
                    uint64_t comp=0,vt=0,carrier=0,slots=0,record=0;int32_t count=0;
                    bool ok=mod::worldcargo::carrierCallsDiffer(*sampler).empty()
                        &&sampler->read(anchor.entity+mod::game::DSPlayerEntity::CarrierComponent,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+mod::game::DSBaggage2CarrierComponent::Vtable&&sampler->read(comp+mod::game::DSBaggage2CarrierComponent::Carrier,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    for(int32_t i=0;ok&&i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                        if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                        if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                        uint64_t stack=0;int32_t n=0;uint64_t recs=0;
                        if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&n,4)&&n>0&&n<=32&&sampler->read(stack+0x18,&recs,8))
                            sampler->read(recs+8ull*uint32_t(n-1),&record,8);}
                    if(!ok||!record)note("CARGO hand refused: no carrier, no back case or the calls differ\n");
                    else{reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(carrier,uint32_t(*hand),record,2,1);
                        std::ostringstream o;o<<"CARGO hand "<<*hand<<": record 0x"<<std::hex<<record<<" moved\n";note(o.str().c_str());}
#endif
                }
                    break;}
                case Lab::ToCart:{
                if(auto load=mod::puppet::parseCargoCommand(text,mod::runStamp(),"tocart");load&&*load>0&&*load<=12&&anchor.entity&&anchor.pose.available) {
                    // Lab: the top N cases of the porter's back onto the nearest attached cart (its one slot, type 0) with
                    // the game's own calls (remove 2c50150 as above, insert 2c7dbd0(cart carrier, 0, record, 2, 1)).
#ifdef _WIN32
                    uint64_t comp=0,vt=0,carrier=0,slots=0;int32_t count=0;
                    bool ok=mod::worldcargo::carrierCallsDiffer(*sampler).empty()
                        &&sampler->read(anchor.entity+mod::game::DSPlayerEntity::CarrierComponent,&comp,8)&&comp&&sampler->read(comp,&vt,8)&&vt==sampler->base+mod::game::DSBaggage2CarrierComponent::Vtable&&sampler->read(comp+mod::game::DSBaggage2CarrierComponent::Carrier,&carrier,8)&&carrier
                        &&sampler->read(carrier+0x10,&count,4)&&count>0&&count<64&&sampler->read(carrier+0x18,&slots,8)&&slots;
                    uint64_t cart=0;double best=1e18;auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:censusNow().carts(*sampler))if(c.attached){double d=0;for(int k=0;k<3;++k)d+=(c.position[k]-here[k])*(c.position[k]-here[k]);if(d<best){best=d;cart=c.carrier;}}
                    unsigned moved=0;
                    for(uint32_t n=0;ok&&cart&&n<*load;++n){uint64_t record=0;
                        for(int32_t i=0;i<count&&!record;++i){uint64_t slot=0;uint8_t type=0;int32_t stacks=0;uint64_t arr=0;
                            if(!sampler->read(slots+8ull*uint32_t(i),&slot,8)||!slot||!sampler->read(slot+1,&type,1)||type!=1)continue;
                            if(!sampler->read(slot+0x18,&stacks,4)||stacks<=0||stacks>16||!sampler->read(slot+0x20,&arr,8))break;
                            uint64_t stack=0;int32_t k=0;uint64_t recs=0;
                            if(sampler->read(arr+8ull*uint32_t(stacks-1),&stack,8)&&stack&&sampler->read(stack+0x10,&k,4)&&k>0&&k<=32&&sampler->read(stack+0x18,&recs,8))
                                sampler->read(recs+8ull*uint32_t(k-1),&record,8);}
                        if(!record)break;
                        reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(sampler->base+0x2c50150)(carrier,record,0x4f,1,0);
                        reinterpret_cast<void(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(sampler->base+0x2c7dbd0)(cart,0,record,2,1);++moved;}
                    note(("CARGO tocart: "+std::to_string(moved)+" cases moved"+(cart?"\n":" (no attached cart)\n")).c_str());
#endif
                }
                    break;}
                case Lab::Delete:{
                if(auto erase=mod::puppet::parseCargoCommand(text,mod::runStamp(),"delete");erase&&cargoDelete){cargoDelete(*erase);note(("CARGO delete id="+std::to_string(*erase)+"\n").c_str());}
                    break;}
                case Lab::Part:{
                if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"part");code&&partToggle&&otherBodies&&!otherBodies->keys().empty()) {
                    // Research: "part <index*2+on> <stamp>" switches one art part of the first other player's body.
                    bool ok=partToggle(otherBodies->entity(otherBodies->keys().front()),*code/2,*code&1);
                    note(("PART "+std::to_string(*code/2)+(*code&1?" on":" off")+(ok?"\n":" failed\n")).c_str());
                }
                    break;}
                case Lab::Stream:{
                if(auto stream=mod::puppet::parseCargoCommand(text,mod::runStamp(),"stream");stream) {
#ifdef _WIN32
                    // Research: the game's own save sections over a memory buffer (game_offsets.md, "Save sections").
                    // "stream 1" writes the weather forecast section to stream-weather.bin beside the command file,
                    // "stream 2" reads that file into this game's forecast, "stream 3" writes it again as
                    // stream-weather-after.bin (to compare).
                    const mod::ImageBase base=sampler->base;uint64_t forecast=0;auto file=rideCommand.parent_path()/(*stream==3?"stream-weather-after.bin":"stream-weather.bin");
                    if(!sampler->read(base+0x7bf83b8,&forecast,8)||!forecast)note("STREAM no forecast object\n");
                    else if(*stream==1||*stream==3){
                        static std::vector<uint8_t> buffer(1<<20);alignas(16) static uint8_t memory[0x30],writer[0x1000];
                        std::memset(memory,0,sizeof memory);std::memset(writer,0,sizeof writer);
                        reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,1,buffer.data(),int32_t(buffer.size()));
                        reinterpret_cast<void(*)(void*,void*,uint32_t,uint32_t)>(base+0x1d3d420)(writer,memory,0x40,0x2000);
                        reinterpret_cast<void(*)(void*,void*)>(base+0x2e1e990)(reinterpret_cast<void*>(forecast),writer);
                        reinterpret_cast<void(*)(void*)>(base+0x1d3e8d0)(writer);
                        uint64_t begin=0,cursor=0;std::memcpy(&begin,memory+0x18,8);std::memcpy(&cursor,memory+0x20,8);size_t n=size_t(cursor-begin);
                        if(n>buffer.size())n=0;
                        std::ofstream(file,std::ios::binary).write(reinterpret_cast<const char*>(buffer.data()),std::streamsize(n));
                        uint32_t sum=0;for(size_t i=0;i<n;++i)sum=sum*31+buffer[i];
                        std::ostringstream o;o<<"STREAM wrote weather section: "<<n<<" bytes, sum "<<std::hex<<sum<<std::dec<<"\n";note(o.str().c_str());
                    }
                    else if(*stream==2){
                        std::ifstream in(file,std::ios::binary);static std::vector<uint8_t> buffer;buffer.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
                        if(buffer.empty())note("STREAM no file to read\n");
                        else{
                            alignas(16) static uint8_t memory[0x30],reader[0x200];std::memset(memory,0,sizeof memory);std::memset(reader,0,sizeof reader);
                            reinterpret_cast<void(*)(void*,uint8_t,void*,int32_t)>(base+0x18fc750)(memory,0,buffer.data(),int32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,uint16_t,void*,uint32_t)>(base+0x1d3d270)(reader,0,memory,uint32_t(buffer.size()));
                            reinterpret_cast<void(*)(void*,void*)>(base+0x2e12520)(reinterpret_cast<void*>(forecast),reader);
                            std::ostringstream o;o<<"STREAM read weather section: "<<buffer.size()<<" bytes\n";note(o.str().c_str());
                        }
                    }
#endif
                }
                    break;}
                case Lab::Gear:{
                if(auto churn=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gear");churn&&*churn==9&&gears&&otherBodies&&sampler) {
                    // "gear 9": for each other player's body, its subtree as the gear copies stand there (class, parent, helper mover,
                    // position; the baby's offset from the pod), to see why the baby floats outside the pod. Reads only.
                    for(auto& v:othersShown){
                        auto body=otherBodies->entity(v.id);
                        note(("GEARBODY player "+std::to_string(v.id)+" body "+std::to_string(body)+"\n").c_str());
                        if(body)for(auto& row:mod::gear::describeBody(*sampler,body,sampler->base,[this](uint64_t e)->std::optional<std::array<double,3>>{
                                auto p=mod::puppet::readEntityPose(*sampler,e);if(!p.available)return std::nullopt;return p.position;}))note((row+"\n").c_str());
                    }
                } else if(churn&&gears) {
                    // Test: "gear 1" hides and shows the partner's gear copies 40 times; "gear 2" removes them all
                    // (the mirror makes them again), 10 times, 6 s apart. To find what upsets the game's culling tree.
                    gearChurnMode=*churn;gearChurnLeft=*churn==1?80:10;gearChurnAt=0;
                    note(("GEAR test: churn mode "+std::to_string(*churn)+"\n").c_str());
                }
                    break;}
                case Lab::Upgrade:{
                if(auto up=mod::puppet::parseCargoCommand(text,mod::runStamp(),"upgrade");up) {
                    // Test: "upgrade 0" lists this porter's and the partner's structures with their levels;
                    // "upgrade ID" takes structure ID one level up as its menu would (materials delivered, level-up queued).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+mod::game::DSConstructionPointManager::Slot,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
                        auto all=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto api=mod::roads::nativeLevels(*sampler);std::ostringstream o;
                        for(auto& r:all){
                            if(r.id<mod::structures::PlayerFirst)continue;
                            if(!*up){o<<"STRUCT id "<<r.id<<" type "<<int(r.type)<<" state "<<int(r.state)<<" level "<<r.level<<" at "<<int(r.at.position[0])<<","<<int(r.at.position[1])<<" own";for(auto v:r.own)o<<" "<<v;o<<"\n";}
                            else if(r.id==*up){o<<"STRUCT test: upgrade of "<<r.id<<" from level "<<r.level<<": "<<api.upgrade(r.object,r.level+1)<<"\n";}
                            else if(*up>=1000000&&r.id==(*up-1000000)/10){mod::roads::Set s{};s[(*up-1000000)%10%6]=50;api.deliver(r.object,s);o<<"STRUCT test: 50 of material "<<(*up-1000000)%10<<" delivered to "<<r.id<<"\n";}
                        }
                        note(o.str().empty()?"STRUCT test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("STRUCT test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::Supply:{
                if(auto sp=mod::puppet::parseCargoCommand(text,mod::runStamp(),"supply");sp) {
                    // Test (groupsupply.h): "supply 0" lists the structures with an online id (key, record id, owner,
                    // level, durability, this porter's, listed, others' materials and his repairs); "supply 2000000 +
                    // ID*10 + M" (10000000 + ID*10 + M for an ID of 100000 or more) repairs structure ID with 50 of material M as this porter (the menu's routines);
                    // "supply 3000000 + ID" wears it to half its durability (a lab write, to see a repair arrive).
                    try{
                        uint64_t manager=0;sampler->read(sampler->base+mod::game::DSConstructionPointManager::Slot,&manager,8);if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
                        auto table=mod::structures::readTable(*sampler,manager,sampler->base,imageSize);auto all=mod::groupsupply::read(*sampler,sampler->base,imageSize);std::ostringstream o;
                        auto idOf=[&](uint64_t object){for(auto& r:table)if(r.object==object)return r.id;return 0u;};
                        auto list=[&](const mod::groupsupply::Set& s){std::string x;for(auto v:s)x+=" "+std::to_string(v);return x;};
                        for(auto& s:all){
                            const uint32_t id=idOf(s.object);
                            if(!*sp)o<<"SUPPLY key "<<s.key<<" id "<<id<<" type "<<int(s.type)<<" owner "<<int(s.owner)<<" level "<<s.level<<"/"<<s.top<<" durability "<<s.durability
                                   <<" own"<<list(s.own)<<" listed"<<list(s.listed)<<" net"<<list(s.net)<<" repair"<<list(s.repair)<<"\n";
                            else if(*sp>=3000000&&*sp<10000000&&id==*sp-3000000){
                                uint64_t config=0;float most=0;const uint32_t i=std::min<uint32_t>(std::max<uint32_t>(s.level,1)-1,4);
                                if(sampler->read(s.object+0x90,&config,8)&&config&&sampler->read(config+0xa0+4*i,&most,4)&&std::isfinite(most)&&most>0){
                                    float half=most/2;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
                                    std::memcpy(reinterpret_cast<void*>(s.object+0xd8),&half,4);
#endif
                                    o<<"SUPPLY test: "<<id<<" worn from "<<s.durability<<" to "<<half<<" of "<<most<<"\n";}
                                else o<<"SUPPLY test: "<<id<<" does not wear\n";}
                            else if(((*sp>=2000000&&*sp<3000000)||*sp>=10000000)&&id==(*sp-(*sp>=10000000?10000000:2000000))/10){
                                if(!supplyApi&&!supplyTried){supplyTried=true;try{supplyApi=mod::groupsupply::nativeApi(*sampler);}catch(const std::exception& e){o<<"SUPPLY unavailable: "<<e.what()<<"\n";}}
                                if(supplyApi){mod::groupsupply::Set c{};c[*sp%10%6]=50;const float a=supplyApi->deliverRepair(s.object,c);
                                    o<<"SUPPLY test: 50 of material "<<*sp%10%6<<" repaired into "<<id<<": durability +"<<a<<"\n";}}
                        }
                        note(o.str().empty()?"SUPPLY test: nothing\n":o.str().c_str());
                    }catch(const std::exception& e){note((std::string("SUPPLY test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::VoidOut:{
                if(auto vo=mod::puppet::parseCargoCommand(text,mod::runStamp(),"voidout");vo&&anchor.pose.available) {
                    // Test: "voidout 0" lists the craters; "voidout N" adds a crater of N metres 70 m ahead of this porter
                    // (area: the one an existing crater names, or 0), as the partner's crater would be added.
                    auto table=mod::voidout::read(*sampler,sampler->base);std::ostringstream o;
                    o<<"VOIDOUT test: "<<(table.readable?"":"(unreadable) ")<<table.craters.size()<<" craters, counter "<<table.counter<<"\n";
                    for(auto& k:table.craters)o<<"VOIDOUT crater "<<k.id<<" at "<<int(k.position[0])<<","<<int(k.position[1])<<","<<int(k.position[2])<<" r "<<k.radius<<" area "<<k.area<<(k.active?" active":"")<<(k.disabled?" disabled":"")<<"\n";
                    if(*vo){
                        try{auto add=mod::voidout::nativeAdd(*sampler,[this](const std::string& row){note(row.c_str());});auto t=mod::puppet::transform(anchor.pose);mod::voidout::Crater k;k.radius=float(*vo);
                            for(int i=0;i<3;++i)k.position[size_t(i)]=t.position[size_t(i)]+70*double(t.rotation[size_t(3+i)]);
                            k.area=mod::voidout::nativeArea(*sampler)();k.yaw=0.7f;o<<"VOIDOUT test: area "<<k.area<<"\n";
                            // N >= 1000: a crater of N-1000 metres (as it was when the partner link told the two apart).
                            bool own=*vo>=1000;if(own)k.radius=float(*vo-1000);
                            auto id=add(k);if(id&&!own)craterReceived.insert(id);o<<"VOIDOUT test: crater "<<id<<(id?" added":" refused")<<(own?" as this game's own":"")<<"\n";}
                        catch(const std::exception& e){o<<"VOIDOUT test unavailable: "<<e.what()<<"\n";}
                    }
                    note(o.str().c_str());
                }
                    break;}
                case Lab::Paver:{
                if(auto pv=mod::puppet::parseCargoCommand(text,mod::runStamp(),"paver");pv) {
                    // Test: "paver 0" lists the auto-pavers with their place in the game's online ledger (roads.h, Ledger);
                    // "paver ID*10+K" delivers 100 of material K to paver ID as this player would at its terminal;
                    // "paver 1000000+ID" delivers everything it still needs. 2000000 more does the same and also
                    // queues it for devoteHighwayResources, as the terminal does.
                    try{
                        auto api=mod::roads::nativeApi(*sampler);auto all=mod::roads::readPavers(*sampler,sampler->base);
                        const bool queued=*pv>=2000000;const uint32_t code=queued?*pv-2000000:*pv;
                        uint32_t id=code>=1000000?code-1000000:code/10;std::ostringstream o;
                        if(!*pv){
                            auto ledger=mod::roads::readLedger(*sampler,sampler->base);
                            o<<"ROAD test: "<<all.size()<<" pavers, ledger "<<(ledger.read?std::to_string(ledger.shares.size())+" shares, "+std::to_string(ledger.seen.size())+" answers seen":std::string("unreadable"))<<"\n";
                            for(auto& p:all){auto need=api.missing(p.address);double at[3]{};sampler->read(p.address+0x40,at,24);
                                o<<"ROAD paver "<<p.id<<" level "<<p.level<<" at "<<int(at[0])<<","<<int(at[1])<<" own";for(auto v:p.own)o<<" "<<v;o<<" net";for(auto v:p.net)o<<" "<<v;o<<" needs";for(auto v:need)o<<" "<<v;int32_t pending[6]{};if(sampler->read(p.address+0x524,pending,sizeof pending)){o<<" online pending";for(auto v:pending)o<<" "<<v;}
                                // Its ledger entry: the share of others' materials it takes, the paver built first, what it
                                // would still take per material ("-": no cap), and the last totals the server answered.
                                if(auto sh=ledger.shares.find(p.id);ledger.read&&sh==ledger.shares.end())o<<" ledger none";
                                else if(ledger.read){
                                    o<<" share "<<sh->second.factor;
                                    if(sh->second.after>=0){o<<" after "<<sh->second.after;bool known=false;for(auto& q:all)if(q.id==uint32_t(sh->second.after)){known=true;o<<" (level "<<q.level<<")";}if(!known)o<<" (unknown)";}
                                    mod::roads::Set h{};uint8_t uncapped=0;
                                    if(mod::roads::held(*sampler,p.address,h)&&sampler->read(p.address+0x5c4,&uncapped,1)){o<<" room";for(auto v:mod::roads::room(need,h,sh->second.factor,uncapped!=0)){if(v==mod::roads::Unlimited)o<<" -";else o<<" "<<v;}}
                                }
                                for(uint32_t k=0;k<mod::roads::Kinds;++k)if(auto f=ledger.seen.find({p.id,k});f!=ledger.seen.end())o<<" answered "<<k<<":"<<f->second.last<<" taken "<<f->second.taken;
                                o<<"\n";}
                        }else{
                            bool found=false;
                            for(auto& p:all)if(p.id==id){found=true;mod::roads::Set s{};if(code>=1000000)s=api.missing(p.address);else s[code%10%mod::roads::Kinds]=100;
                                api.deliver(p.address,s);o<<"ROAD test: delivered to paver "<<id<<":";for(auto v:s)o<<" "<<v;
                                if(queued)o<<(api.devote(id,s)?", queued for the server":", not queued (no highway manager)");
                                o<<"\n";}
                            if(!found)o<<"ROAD test: no paver "<<id<<"\n";
                        }
                        note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ROAD test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::Gazer:{
                if(auto gz=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gazer");gz&&anchor.pose.available) {
                    // Test: "gazer 1" destroys the nearest living gazer the way a partner's kill does ("gazer 2": the nearest with a body).
                    auto at=mod::puppet::transform(anchor.pose).position;double best=1e18;uint64_t pick=0;uint32_t lod=0;
                    for(auto& g:censusNow().gazers(*sampler)){
                        double p[3]{};if(!(g.life>0)||mod::bts::dynamic(g.flags)||(*gz==2&&g.lod!=2)||!sampler->read(g.address+0x28,p,24))continue;
                        double d=(p[0]-at[0])*(p[0]-at[0])+(p[1]-at[1])*(p[1]-at[1]);if(d<best){best=d;pick=g.address;lod=g.lod;}
                    }
                    try{if(pick){mod::bts::nativeDestroy(*sampler)(pick);censusNow().invalidate();}}catch(const std::exception&){pick=0;}
                    std::ostringstream o;o<<"BT test: "<<(pick?"destroyed the nearest gazer":"no living gazer")<<" at "<<std::sqrt(best)<<" m lod "<<lod<<"\n";note(o.str().c_str());
                }
                    break;}
                case Lab::GazerWatch:{
                // `gazerwatch 1` (game thread, opt-in): install the pinned gazer update detour in observation mode; it
                // records death edges and writes no game object. `gazerwatch 0` restores it; `gazerwatch 2` reports.
                if(auto v=mod::puppet::parseCargoCommand(text,mod::runStamp(),"gazerwatch")){
                    if(*v==0){
                        mod::gazerhook::uninstall();
                        note("GAZERWATCH off: the update detour is back, queued events and arm requests dropped\n");
                    } else if(*v==1){
                        if(mod::gazerhook::observing())note("GAZERWATCH already on\n");
                        else try{
                            mod::gazerhook::install(*sampler);
                            note("GAZERWATCH on: death edges recorded; no game object is written, the kill path is off\n");
                        }catch(const std::exception& e){
                            note((std::string("GAZERWATCH unavailable: ")+e.what()+"\n").c_str());
                        }
                    } else {
                        std::ostringstream o;o<<"GAZERWATCH "<<(mod::gazerhook::observing()?"on":"off")
                            <<" calls "<<mod::gazerhook::calls()<<" lost "<<mod::gazerhook::lost()
                            <<" epoch "<<mod::gazerhook::epoch()<<" arms "<<mod::gazerhook::pendingArms()
                            <<" kill "<<(mod::gazerhook::KillPathEnabled?"enabled":"disabled")<<"\n";note(o.str().c_str());
                    }
                }
                    break;}
                case Lab::Catcher:{
                if(auto catcher=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcher");catcher) {
                    // Research: the game's catcher (boss BT) control command: 0 bring at the player, 1 return, 4 force off.
                    if(mod::labpins::catcherCommandDiffers(*sampler).empty()){
                        if(*catcher>=100){
                            // "catcher 100+N": takes N percent off this game's first catcher, as a hit here would.
                            auto all=mod::bts::readCatchers(*sampler,sampler->base);
                            if(!all.empty()){float next=std::max(all[0].percent-float(*catcher-100),mod::bts::HealthSync::Floor);mod::bts::nativeHurt(*sampler)(all[0],next);}
                            note(all.empty()?"BT test: no catcher with a body\n":("BT test: catcher at "+std::to_string(all[0].percent)+" % hurt by "+std::to_string(*catcher-100)+"\n").c_str());
                        }else{
                        reinterpret_cast<void(*)(uint8_t)>(sampler->base+mod::game::CatcherNative::Command)(uint8_t(*catcher));
                        note(("BT test: catcher command "+std::to_string(*catcher)+"\n").c_str());
                        }
                    }else note("BT test: catcher command function differs\n");
                }
                    break;}
                case Lab::CartDel:{
                if(auto del=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartdel");del) {
                    // Research: remove a GameActor by id the way the cargo manager removes a cart whose record went away
                    // (0x2c94a1b): 0x22fbd10(GameActor manager *(image+0x7bbb8c0), &id) -> true when its unit removed it.
                    uint64_t actors=0;static const uint8_t want[8]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c};
                    if(sampler->read(sampler->base+mod::game::GameActorManager::Slot,&actors,8)&&actors&&mod::codepins::differs(*sampler,"actor remove",0x22fbd10,want,8).empty()){
                        uint32_t id=*del;bool ok=reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(sampler->base+0x22fbd10)(actors,&id);
                        note(("CART test: remove actor "+std::to_string(id)+(ok?" done\n":" not found\n")).c_str());
                    }else note("CART test: removal function differs\n");
                }
                    break;}
                case Lab::CartMove:{
                if(auto move=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartmove");move&&anchor.pose.available) {
                    // Research: every floating carrier (a cargo-manager carrier of type 2, entity = carrier +0x20 - 0x20,
                    // vtable image+0x3d5fed0) put N m east of this porter with the game's SetWorldTransform (0x2361ea0).
                    uint64_t manager=0,list=0;int32_t count=0;unsigned moved=0;
                    if(sampler->read(sampler->base+mod::game::DSBaggage2Manager::Slot,&manager,8)&&manager&&sampler->read(manager+mod::game::DSBaggage2Manager::CarrierCount,&count,4)&&sampler->read(manager+mod::game::DSBaggage2Manager::Carriers,&list,8)&&list&&count>0&&count<4096){
                        for(int32_t i=0;i<count;++i){uint64_t c=0,inner=0,vt=0;uint32_t type=0;
                            if(!sampler->read(list+8ull*i,&c,8)||!c||!sampler->read(c,&type,4)||type!=2||!sampler->read(c+0x20,&inner,8)||!inner)continue;
                            uint64_t e=inner-mod::game::WeakPtrRTTITarget::Bias;if(!sampler->read(e,&vt,8)||vt!=sampler->base+mod::game::DSHoveringCartEntity::Vtable)continue;
                            auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*move);
                            // The game's own cart placement (0x2cb2e00) teleports the entity with a message (vtable
                            // image+0x3dd96b8, +8 byte 0, +0x10 position, +0x28 rotation) sent by 0x235c990(entity, &msg, 0).
                            alignas(16) uint8_t msg[0x60]{};uint64_t mv=sampler->base+mod::game::MsgDSBaggage2SetWorldTransform::Vtable;std::memcpy(msg,&mv,8);
                            std::memcpy(msg+0x10,t.position.data(),24);std::memcpy(msg+0x28,t.rotation.data(),36);
                            reinterpret_cast<void(*)(uint64_t,uint8_t*,uint32_t)>(sampler->base+0x235c990)(e,msg,0);++moved;}}
                    note(("CART test: moved "+std::to_string(moved)+" carts\n").c_str());
                }
                    break;}
                case Lab::CartLink:{
                if(auto link=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cartlink");link&&anchor.entity&&anchor.pose.available) {
                    // Research (game_offsets.md, floating carriers): the game's one link routine 0x265a260(cart, entity or 0,
                    // bool), as Attach and Detach Carrier call it. "cartlink 0": the nearest cart let go; 1: linked to this
                    // porter; 2: linked to the vehicle he rides. The cart's mode (+0x698: 1 ridden, 2 pulled) and puller id
                    // (+0x77c) are logged before and after.
#ifdef _WIN32
                    const mod::carts::Cart* best=nullptr;double bestD=1e18;auto all=censusNow().carts(*sampler);auto here=mod::puppet::transform(anchor.pose).position;
                    for(auto& c:all){double d=std::hypot(c.position[0]-here[0],c.position[1]-here[1]);if(c.entity&&d<bestD){bestD=d;best=&c;}}
                    uint64_t target=*link==1?anchor.entity:*link==2?(localVehicle.riding?localVehicle.entity:0):0;
                    if(*link==3){std::ostringstream o;o<<"CART list "<<all.size()<<" carts";
                        // Stranded Together F5: read-only chain root and N-player hold from the same validated cart
                        // pose path (carts::read above). Nothing is linked, made or moved; the unverified +0x77c
                        // layout shows here so a live run can prove or refute it.
                        uint32_t samActor=mod::game::GameActor::NoActor,vehicleActor=mod::game::GameActor::NoActor;
                        if(anchor.entity)sampler->read(anchor.entity+mod::game::Entity::ActorId,&samActor,4);
                        if(localVehicle.riding&&localVehicle.entity)sampler->read(localVehicle.entity+mod::game::Entity::ActorId,&vehicleActor,4);
                        std::map<uint32_t,uint64_t> cartEntity;for(auto& c:all)cartEntity[c.id]=c.entity;
                        auto nextPuller=[&](uint32_t id)->uint32_t{
                            auto it=cartEntity.find(id);uint32_t p=mod::game::GameActor::NoActor;
                            if(it!=cartEntity.end()&&it->second&&sampler->read(it->second+mod::vehicleextra::CartPullerOffset,&p,4))return p;
                            return mod::game::GameActor::NoActor;};
                        for(auto& c:all){uint32_t m=0,id=0;if(c.entity){sampler->read(c.entity+0x698,&m,4);sampler->read(c.entity+0x77c,&id,4);}
                            const uint32_t root=mod::vehicleextra::rootOfChain(c.id,nextPuller);
                            mod::vehicleextra::CarrierHoldIn in;in.rootId=root;in.localSamId=samActor;
                            in.samRides=rider.riding()&&c.entity&&c.entity==rider.truck();
                            in.towedByOwnedVehicle=vehicleActor!=mod::game::GameActor::NoActor&&root==vehicleActor;
                            const auto hold=mod::vehicleextra::classifyHold(in);
                            o<<" | id "<<c.id<<" at "<<int(c.position[0])<<","<<int(c.position[1])<<","<<int(c.position[2])<<" attached "<<c.attached<<" mode "<<m<<" puller 0x"<<std::hex<<id<<" root 0x"<<root<<std::dec<<" hold "<<mod::vehicleextra::holdName(hold);}
                        note((o.str()+"\n").c_str());}
                    else if(!mod::labpins::cartLinkDiffers(*sampler).empty())note("CART link refused: the link routine differs\n");
                    else if(!best||bestD>30)note("CART link: no cart within 30 m\n");
                    else if(*link==2&&!target)note("CART link: this porter rides no vehicle\n");
                    else{
                        auto mode=[&]{uint32_t m=0,id=0;sampler->read(best->entity+0x698,&m,4);sampler->read(best->entity+0x77c,&id,4);std::ostringstream o;o<<"mode "<<m<<" puller 0x"<<std::hex<<id;return o.str();};
                        std::string before=mode();
                        reinterpret_cast<void(*)(uint64_t,uint64_t,bool)>(sampler->base+mod::labpins::CartLink)(best->entity,target,false);censusNow().invalidateCarts();
                        std::ostringstream o;o<<"CART link "<<*link<<" cart "<<best->id<<" at "<<int(bestD)<<" m: "<<before<<" -> "<<mode()<<"\n";note(o.str().c_str());}
#else
                    note("CART link needs the game\n");
#endif
                }
                    break;}
                case Lab::Cart:{
                if(auto cart=mod::puppet::parseCargoCommand(text,mod::runStamp(),"cart");cart&&anchor.pose.available) {
                    // "cart N": a Floating Carrier (Lv. 1) N m east, made as the game makes one: its cargo record set down
                    // there (CreateBaggage), which the game deploys as a cart (carts.h). A cart made by the actor creator
                    // alone had no carrier-table entry and its cargo menu crashed the game.
                    if(!cargoCreate)note("CART test: cargo create unavailable\n");
                    else{auto t=mod::puppet::transform(anchor.pose);t.position[0]+=double(*cart);t.position[2]+=.5;t.rotation={1,0,0,0,1,0,0,0,1};
                        cargoCreate(mod::carts::FloatingCarrier,t);
                        std::ostringstream o;o<<"CART test: carrier record set down at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());}
                }
                    break;}
                case Lab::CatcherEnd:{
                if(auto reason=mod::puppet::parseCargoCommand(text,mod::runStamp(),"catcherend");reason) {
                    // Research: the game's end-of-fight message to every active catcher (0x2a6cf20(manager, -1, &reason,
                    // 0, 0)); the reasons it is called with differ in what the fight leaves (a cleared sphere or not).
                    uint64_t manager=0;
                    if(mod::labpins::catcherEndDiffers(*sampler).empty()&&sampler->read(sampler->base+mod::game::DSCatcherManager::Slot,&manager,8)&&manager){
                        uint32_t hash=*reason;reinterpret_cast<void(*)(uint64_t,int32_t,const uint32_t*,uint32_t,uint32_t)>(sampler->base+mod::game::CatcherNative::EndReason)(manager,-1,&hash,0,0);
                        note(("BT test: catcher end reason "+std::to_string(hash)+"\n").c_str());
                    }else note("BT test: catcher end function differs\n");
                }
                    break;}
                case Lab::Rain:{
                if(auto rain=mod::puppet::parseCargoCommand(text,mod::runStamp(),"rain");rain&&anchor.pose.available) {
                    // Test: "rain <seconds>" places the game's own timed rain around this porter (the influence the shared
                    // rain uses), so a host can have timefall on demand.
                    try{
                        auto api=mod::weather::nativeApi(*sampler);auto at=mod::puppet::transform(anchor.pose).position;
                        bool ok=api.influence(mod::weather::Mode::Rain,at,250.f,float(std::min<uint32_t>(*rain,900)),0);
                        std::ostringstream o;o<<"WEATHER test: rain for "<<*rain<<" s at "<<at[0]<<","<<at[1]<<","<<at[2]<<(ok?" placed":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("WEATHER test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::UnitLose:{
                if(auto lose=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unitlose");lose) {
                    // Test: "unitlose <mission id * 10 + n>" removes this game's cargo of unit n and leaves the unit undelivered
                    // (so the player can only make a partial hand-in).
                    uint64_t id=*lose/10;uint8_t n=uint8_t(*lose%10);unsigned removed=0;uint64_t manager=0;
                    if(cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: cargo of unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<" removed ("<<removed<<")\n";note(o.str().c_str());
                }
                    break;}
                case Lab::Unit:{
                if(auto unit=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unit");unit) {
                    // Test: "unit <mission id * 10 + n>" marks unit n of that order delivered in this game (as a hand-in would).
                    uint64_t id=*unit/10;uint8_t n=uint8_t(*unit%10);bool done=false;
                    for(auto& u:mod::orders::readUnits(*sampler,sampler->base))if(u.mission==id&&u.unit==n&&u.state==mod::orders::NotDelivered){
#ifdef _WIN32
                        *reinterpret_cast<uint16_t*>(u.stateAt)=mod::orders::Delivered;done=true;
#endif
                    }
                    // ... and removes this game's cargo of that unit, wherever it is (as if the partner had handed it in).
                    unsigned removed=0;uint64_t manager=0;
                    if(done&&cargoDelete&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
                        for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords))
                            if(r.mission==id&&r.unit==n){cargoDelete(r.index);++removed;}
                    std::ostringstream o;o<<"ORDER test: unit "<<int(n)<<" of "<<std::hex<<id<<std::dec<<(done?" marked delivered, ":" not waiting, ")<<removed<<" cargo record(s) removed\n";note(o.str().c_str());
                }
                    break;}
                case Lab::Order:{
                if(auto order=mod::puppet::parseCargoCommand(text,mod::runStamp(),"order");order) {
                    // Test: "order <mission id>" asks the game to start that order; + 1000000000 to complete it,
                    // + 2000000000 to give it up (the game's own queued requests, orders.h).
                    try{
                        auto request=mod::orders::nativeRequest(*sampler);uint8_t what=uint8_t(1+*order/1000000000u);uint64_t id=*order%1000000000u;
                        bool ok=what<=3&&request(id,what);
                        std::ostringstream o;o<<"ORDER test: request "<<int(what)<<" id "<<std::hex<<id<<std::dec<<(ok?" accepted":" refused")<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ORDER test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::Goal:{
                if(auto goal=mod::puppet::parseCargoCommand(text,mod::runStamp(),"goal");goal) {
                    // Lab, read-only: "goal <mission id>" logs where the game wants that static order delivered; "goal 0"
                    // logs every main order and every order under way (orders.h, Goal). Nothing of the game is changed.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("ORDER goal refused: needs puppet_probe (the lab's command files)\n");
                    else try{
                        auto call=mod::orders::nativeGoal(*sampler);size_t n=0;
                        for(auto& g:mod::orders::readGoals(*sampler,sampler->base,*goal,call)){note((mod::orders::goalLine(g)+"\n").c_str());++n;}
                        std::ostringstream o;o<<"ORDER goal done "<<n<<"\n";note(o.str().c_str());
                    }catch(const std::exception& e){note((std::string("ORDER goal unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::Finish:{
                if(auto finish=mod::puppet::parseCargoCommand(text,mod::runStamp(),"finish");finish) {
                    // Lab, game thread: "finish <mission id>" completes that main or sub order, whose units are all delivered, the way
                    // the delivery terminal does, story included (graph event, instance mark, completion entry: orders.h, FinishCalls);
                    // "finish <id + 1000000000>" does the same without the graph event. Refuses with a logged reason.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("FINISH refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext||!sampler)note("FINISH refused: not on the game thread\n");
                    else try{
                        auto calls=mod::orders::nativeFinish(*sampler);auto ask=mod::orders::finishAsk(*finish);
                        auto result=mod::orders::finishOrder(*sampler,sampler->base,ask,calls);
                        std::ostringstream head;head<<"FINISH "<<std::hex<<ask.id<<std::dec<<(ask.graph?"":" (no graph event)")<<": ";
                        for(auto& step:result.steps)note((head.str()+step+"\n").c_str());
                        note((head.str()+(result.done?"done":"not done")+"\n").c_str());
                    }catch(const std::exception& e){note((std::string("FINISH unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::Deliver:{
                if(auto order=mod::puppet::parseCargoCommand(text,mod::runStamp(),"deliver");order) {
                    // Lab, game thread: "deliver <mission id>" delivers that order's cargo (every unit's piece in this world) through the
                    // terminal's own chain with no terminal (delivery.h), then checks the six lists the autosave gate reads. The job is
                    // stepped each frame (tickHandin) and logs DELIVERY lines. Refuses with a logged reason.
                    if(!(config.puppetProbe&&!cargoCommand.empty()))note("DELIVERY refused: needs puppet_probe (the lab's command files)\n");
                    else if(!gameContext||!sampler)note("DELIVERY refused: not on the game thread\n");
                    else{std::string why;
                        if(!mod::delivery::lab().start(*sampler,uint64_t(*order),mod::nowMs(),&why))note(("DELIVERY refused: "+why+"\n").c_str());
                        else note("DELIVERY started\n");}
                }
                    break;}
                case Lab::ShelfMove:{
                    // The stamped cargo command may end in a newline. Route it through the common lab parser.
                    if(config.puppetProbe&&!cargoCommand.empty()&&gameContext&&sampler){
                        const auto stamp=mod::runStamp();
                        const auto args=mod::commands::arguments(text,"shelfmove",stamp);
                        if(args||mod::labreads::parseWord(text,stamp,"shelfmove"))
                            note((mod::shelfmove::lab(*sampler,args.value_or(""))+"\n").c_str());
                    }
                    break;}
                case Lab::Facility:{
                    // Lab, game thread: "facility list | verify | raise UNIT STATE | level UNIT LEVEL" (facilitynet.h).
                    if(config.puppetProbe&&!cargoCommand.empty()&&gameContext&&sampler){
                        const auto stamp=mod::runStamp();
                        const auto args=mod::commands::arguments(text,"facility",stamp);
                        if(args||mod::labreads::parseWord(text,stamp,"facility"))
                            note((mod::facilitynet::lab(*sampler,args.value_or(""))+"\n").c_str());
                    }
                    break;}
                case Lab::Mule:{
                if(auto kind=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mule");kind&&anchor.pose.available) {
                    // Test: "mule <kind>" puts the standing MULE nearest to the porter down (0 knocked, 1 fainted, 2 asleep, 3 dead).
                    try{
                        auto defeat=mod::enemies::nativeDefeat(*sampler);auto mules=censusNow().mules(*sampler);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double dx=m.position[0]-here[0],dy=m.position[1]-here[1],d=dx*dx+dy*dy;if(d<bestD){bestD=d;best=&m;}}
                        if(*kind==9){
                            auto alert=mod::enemies::nativeAlert(*sampler);auto camps=censusNow().camps(*sampler);
                            std::ostringstream o;o<<"MULE test: "<<camps.size()<<" camps, phases";for(auto& c:camps)o<<" "<<c.phase;
                            // the camp whose members are nearest is not known here: alert every calm camp (test only)
                            for(auto& c:camps)if(!mod::enemies::alarmed(c.phase))alert(c.uuid);
                            censusNow().invalidate();
                            o<<"; all put on alert\n";note(o.str().c_str());
                        }
                        else if(!best||*kind>3)note("MULE test: none standing, or kind out of range\n");
                        else{defeat(best->address,uint8_t(*kind));censusNow().invalidate();std::ostringstream o;o<<"MULE test: id "<<std::hex<<best->id<<std::dec<<" kind "<<*kind<<" lod "<<best->lod<<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" ("<<std::sqrt(bestD)<<" m)\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULE test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::MuleCargo:{
                if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"muleat");count&&anchor.pose.available) {
                    // Test, read-only: "muleat <n>" logs the n MULEs nearest to the porter (at most 12) as the position sync sees them.
                    auto mules=censusNow().mules(*sampler);auto here=mod::puppet::transform(anchor.pose).position;
                    auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                    std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                    std::ostringstream o;o<<"MULEPOS test: "<<mules.size()<<" MULEs, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                    for(size_t i=0;i<mules.size()&&i<std::min<uint32_t>(*count,12);++i){auto& m=mules[i];
                        o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" lod "<<m.lod<<" state "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]
                         <<" heading "<<mod::enemyposes::heading(m.rotation)<<" "<<metres(m)<<" m"<<(m.rides?" rides":"");
                        {uint32_t f=0;if(m.state==3&&sampler->read(m.address+mod::corpse::FlagsOffset,&f,4))o<<" hidden "<<((f&mod::corpse::HiddenBit)?"yes":"no");}   // a corpse's hide (group_corpse_apply)
                        o<<"\n";}
                    note(o.str().c_str());
                }
                    break;}
                case Lab::MuleMove:{
                if(auto cm=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulemove");cm&&anchor.pose.available) {
                    // Test: "mulemove <cm>" moves the standing MULE nearest to the porter that many centimetres east with the
                    // MULE actor's own teleport (50 is one pull step, 500 a snap), and reads it back.
                    try{
                        auto move=mod::enemyposes::nativeTeleport(*sampler);auto mules=censusNow().mules(*sampler);
                        auto here=mod::puppet::transform(anchor.pose).position;const mod::enemies::Mule* best=nullptr;double bestD=1e18;
                        for(auto& m:mules){if(mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);if(d<bestD){bestD=d;best=&m;}}
                        if(!best||*cm>10000)note("MULEPOS test: none standing, or more than 100 m asked\n");
                        else{mod::enemyposes::Place p;p.position=best->position;p.position[0]+=double(*cm)/100.;p.rotation=mod::enemyposes::upright(mod::enemyposes::heading(best->rotation));
                            bool ok=move(best->address,p);censusNow().invalidate();std::array<double,3> after{};sampler->read(best->address+0x28,after.data(),24);
                            std::ostringstream o;o<<"MULEPOS test: key "<<std::hex<<mod::enemies::key(best->uuid)<<std::dec<<" lod "<<best->lod<<" "<<std::sqrt(bestD)<<" m away, from "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]
                                <<" asked "<<p.position[0]<<","<<p.position[1]<<","<<p.position[2]<<" now "<<after[0]<<","<<after[1]<<","<<after[2]<<(ok?" moved":" REFUSED")<<"\n";note(o.str().c_str());}
                    }catch(const std::exception& e){note((std::string("MULEPOS test unavailable: ")+e.what()+"\n").c_str());}
                }
                    break;}
                case Lab::MuleGoal:{
                if(auto count=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoal");count&&anchor.pose.available) {
                    // Test, read-only (mule_goal.h): "mulegoal <n>" logs the movement goal of the n MULEs with a body nearest to
                    // the porter (at most 12): every link by guarded reads, `unreadable` for one that fails.
                    {
                        auto mules=censusNow().mules(*sampler);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        mules.erase(std::remove_if(mules.begin(),mules.end(),[](const mod::enemies::Mule& m){return m.lod!=2;}),mules.end());
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        size_t n=std::min<size_t>(mules.size(),std::min<uint32_t>(*count,12));
                        std::ostringstream o;o<<"MULEGOAL test: "<<mules.size()<<" MULEs with a body, "<<n<<" shown, porter at "<<here[0]<<","<<here[1]<<","<<here[2]<<"\n";
                        for(size_t i=0;i<n;++i){auto& m=mules[i];
                            o<<"MULEGOAL test: key "<<std::hex<<mod::enemies::key(m.uuid)<<" id "<<m.id<<std::dec<<" life "<<m.state<<" at "<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]<<" dist "<<metres(m)
                             <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,m.address),sampler->base)<<"\n";}
                        note(o.str().c_str());
                    }
                }
                    break;}
                case Lab::MuleGoto:{
                if(auto argument=mod::puppet::parseCargoCommand(text,mod::runStamp(),"mulegoto");argument&&anchor.pose.available) {
                    // Test, a checked write and no call (mule_goal.h): "mulegoto <cm>" gives the nearest walking MULE with a body,
                    // 6 m or more from the porter, a forced destination that many centimetres (at most 5000) east of its own, once;
                    // "mulegoto <cm+1000000>" writes it every tick for 5 s. The goal is logged twice a second, and for 3 s after.
                    // "mulegoto <cm+2000000>": once, for the nearest MULE that stands at its walk goal, watched for 20 s.
                    auto wanted=mod::mulegoal::ask(*argument);
                    if(!wanted)note("MULEGOAL test: forced refused: offset over 5000 cm\n");
                    else if(muleGoto.active)note("MULEGOAL test: forced refused: the last mulegoto is still watched\n");
                    else{
                        auto mules=censusNow().mules(*sampler);auto here=mod::puppet::transform(anchor.pose).position;
                        auto metres=[&](const mod::enemies::Mule& m){double d=0;for(int k=0;k<3;++k)d+=(m.position[k]-here[k])*(m.position[k]-here[k]);return std::sqrt(d);};
                        std::sort(mules.begin(),mules.end(),[&](const mod::enemies::Mule& a,const mod::enemies::Mule& b){return metres(a)<metres(b);});
                        auto writable=mod::mulegoal::nativeWritable();const mod::enemies::Mule* best=nullptr;mod::mulegoal::Chain chain;std::string last="no standing MULE with a body";unsigned looked=0;
                        for(auto& m:mules){if(m.lod!=2||mod::enemies::condition(m.state,m.flags)!=mod::enemies::Up||m.state==5)continue;
                            if(++looked>12)break;
                            chain=mod::mulegoal::read(*sampler,sampler->base,m.address);last=mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable);
                            // "<cm+2000000>": a MULE that stands at its walk goal (everything else as for a walking one).
                            if(wanted->standing){if(last=="not walking"&&mod::mulegoal::refusal(*sampler,sampler->base,chain,m.position,here,writable,false).empty()){best=&m;break;}
                                if(last.empty())last="it walks";continue;}
                            if(last.empty()){best=&m;break;}}
                        if(!best)note(("MULEGOAL test: forced refused: none of the "+std::to_string(std::min(looked,12u))+" nearest can be forced, the last: "+last+"\n").c_str());
                        else{
                            auto destination=mod::mulegoal::east(*chain.destination,wanted->cm);uint64_t key=mod::enemies::key(best->uuid);
                            { std::ostringstream o;o<<"MULEGOAL test: forced before key "<<std::hex<<key<<std::dec<<" cm "<<wanted->cm<<" repeat "<<(wanted->repeat?1:0)<<" to "<<destination[0]<<","<<destination[1]<<","<<destination[2]
                                <<" at "<<best->position[0]<<","<<best->position[1]<<","<<best->position[2]<<" dist "<<metres(*best)<<mod::mulegoal::describe(chain,sampler->base)<<"\n";note(o.str().c_str()); }
                            auto why=mod::mulegoal::force(*sampler,sampler->base,chain,best->position,here,destination,!wanted->standing,writable,mod::mulegoal::nativePoke());
                            { std::ostringstream o;o<<"MULEGOAL test: forced after key "<<std::hex<<key<<std::dec<<" result "<<(why.empty()?"written":"REFUSED: "+why)
                                <<mod::mulegoal::describe(mod::mulegoal::read(*sampler,sampler->base,best->address),sampler->base)<<"\n";note(o.str().c_str()); }
                            if(why.empty()){auto& g=muleGoto;g=MuleGoto{};g.active=true;g.first=false;g.key=key;g.chain=chain;g.destination=destination;g.writes=1;
                                g.until=wanted->repeat?now+mod::mulegoal::RepeatMs:now;g.watchUntil=g.until+(wanted->standing?mod::mulegoal::StandingWatchMs:mod::mulegoal::WatchMs);g.logAt=now+mod::mulegoal::LogMs;}
                        }
                    }
                }
                    break;}
                case Lab::Unbuild:{
                if(auto mask=mod::puppet::parseCargoCommand(text,mod::runStamp(),"unbuild");mask&&unconstruct&&anchor.entity&&anchor.pose.available) {
                    // Removal experiment: "unbuild <mask> <stamp>", a 6 x 6 x 10 m box around the point 4 m in front of the
                    // porter; mask bit 1 = owner 1, bit 2 = owner 0, bit 4 = owner 2.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                    unconstruct({-3,-3,-5,0},{3,3,5,0},t,*mask&1,*mask&2,*mask&4);
                    note(("UNBUILD mask "+std::to_string(*mask)+"\n").c_str());
                }
                    break;}
                case Lab::Request:{
                if(auto code=mod::puppet::parseCargoCommand(text,mod::runStamp(),"request");code&&constructRequest&&anchor.entity&&anchor.pose.available) {
                    // Research: "request <type + 1000*variant> <stamp>" queues a construction request built by the mod,
                    // 4 m in front of the porter, with a set of the request's flag bytes (game_offsets.md): 0 the wait for
                    // the build effect only (as the game's CreateConstruction export), 1 + the bytes both built and
                    // downloaded requests have, 2 + the built ones, 3 + the save's extra two, 4 = 3 + the upload flag,
                    // 5 no flag at all: built at once, 6 the upload flag only: built at once and uploaded.
                    uint32_t kind=*code%1000,variant=*code/1000;std::vector<uint16_t> flags;
                    if(variant<=4)flags.push_back(0x645);
                    if(variant>=1&&variant<=4)flags.insert(flags.end(),{0x625,0x627,0x631,0x632,0x634,0x63b});
                    if(variant>=2&&variant<=4)flags.insert(flags.end(),{0x641,0x644,0x647});
                    if(variant>=3&&variant<=4)flags.insert(flags.end(),{0x63d,0x63e});
                    if(variant==4||variant==6)flags.push_back(0x620);
                    if(kind>=46||variant>6)note("CONSTRUCT request refused: out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        auto id=constructRequest(uint8_t(kind),t,flags);
                        std::ostringstream o;o<<"CONSTRUCT request type "<<kind<<" variant "<<variant<<" id "<<id<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                    break;}
                case Lab::Construct:{
                if(auto type=mod::puppet::parseCargoCommand(text,mod::runStamp(),"construct");type&&construct&&anchor.entity&&anchor.pose.available) {
                    // Structure experiment: "construct <type> <stamp>" (type < 46; +100 sets the flag) 4 m in front of the porter.
                    bool flag=*type>=100;uint32_t kind=flag?*type-100:*type;
                    if(kind>=46)note("CONSTRUCT refused: type out of range\n");
                    else {
                        auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                        if(l>.5){t.position[0]+=4*fx/l;t.position[1]+=4*fy/l;}
                        construct(uint8_t(kind),t,flag);
                        std::ostringstream o;o<<"CONSTRUCT type "<<kind<<" flag "<<flag<<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"\n";note(o.str().c_str());
                    }
                }
                    break;}
                case Lab::Spawner:{
                if(auto spawn=mod::spawners::parse(text,mod::runStamp());spawn){
                    if(spawn->keyed)spawn->fights=uint8_t(fightCap.value);   // the lab's limit (multiboss cap); the job runner sets its own
                    runSpawner(*spawn,anchor,gameContext);}
                    break;}
                case Lab::BtAreas:{
                if(auto bt=mod::btareas::parse(text,mod::runStamp());bt)runBtAreas(*bt,gameContext);
                    break;}
                case Lab::Snapshot:{
                if(auto snapshot=mod::cargosnapshot::parse(text,mod::runStamp());snapshot){
                    uint64_t manager=0;if(cargoManagerSlot)sampler->read(cargoManagerSlot,&manager,8);
                    mod::cargosnapshot::Context c;if(anchor.pose.available)c.porter=anchor.pose.position;
                    // Only name a porter index when the local player (number 0, localplayer.h) and the carried-record
                    // readers agree on the porter.
                    if(anchor.entity&&sampler->signatures.size()==6){const auto local=localNow();
                        if(local.found()&&local.entity==anchor.entity)
                            if(auto carried=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))
                                for(const auto& r:*carried)c.porters[r.index]=0u;   // the local porter is player number 0
                    }
                    mod::cargosnapshot::scan(*sampler,manager,cargoManagerVtable,*snapshot,c,[this](const std::string& line){note(line.c_str());});
                }
                    break;}
                case Lab::List:{
                if(auto list=mod::puppet::parseCargoCommand(text,mod::runStamp(),"list");list) {
                    // Every record in use within `list` metres of the porter (0 = all): slot, +1c, +20, hash, position.
                    uint64_t manager=0;std::vector<mod::cargo::Record> records;
                    if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8))records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords);
                    std::ostringstream o;o<<"CARGO list "<<records.size()<<" records"<<std::hex;
                    for(auto& r:records){
                        double d=anchor.pose.available?std::hypot(r.position[0]-anchor.pose.position[0],r.position[1]-anchor.pose.position[1]):0;
                        if(*list&&(!anchor.pose.available||d>*list))continue;
                        o<<" | i="<<std::dec<<r.index<<std::hex<<" slot="<<r.slot<<" h=0x"<<r.holder<<" s=0x"<<r.state<<" item=0x"<<r.hash<<std::dec<<" at="<<std::setprecision(7)
                         <<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<std::hex;
                    }
                    note((o.str()+"\n").c_str());
                }
                    break;}
                case Lab::Create:{
                if(auto id=mod::puppet::parseCargoCommand(text,mod::runStamp());!id){}
                else if(!anchor.entity||!anchor.pose.available)note("CARGO refused command: the porter is not readable now\n");
                else {
                    // Two metres behind the porter (the side he just came from is free), half a metre up, upright.
                    auto t=mod::puppet::transform(anchor.pose);double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(l>.5){t.position[0]-=2*fx/l;t.position[1]-=2*fy/l;}
                    t.position[2]+=.5;
                    t.rotation={1,0,0,0,1,0,0,0,1};
                    cargoCreate(*id,t);
                    note(("CARGO create id="+std::to_string(*id)+"\n").c_str());
                }
                    break;}
                case Lab::Asset:
#ifndef COOP_RELEASE
                    if (gameContext) runLabAsset(text, now);
#endif
                    break;
                case Lab::Count:break;
            }
        }
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
