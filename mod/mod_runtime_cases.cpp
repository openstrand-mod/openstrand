// The case ledger on the game thread (caseledger.h, casecourier.h; docs/design/case-ledger.md). The core compares the
// game's cargo records with the server's ledger; this file feeds it the records and the answers, sends its requests through
// the courier, and does its actions with the game's cargo calls. Axes: the core and the server use the wire's (x, y up, z);
// the records and the game's calls use the game's (z up): swapped on the way in and out.
#include "runtime.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    namespace {
        std::array<double,3> swapAxes(const std::array<double,3>& a){return {a[0],a[2],a[1]};}
        const char* kindName(mod::caseledger::Action::Kind k){
            using K=mod::caseledger::Action;
            switch(k){case K::Create:return "create";case K::AddToPorter:return "add";case K::Delete:return "delete";case K::Move:return "move";case K::SetLife:return "setlife";case K::Veto:return "veto";case K::Arrive:return "arrive";}
            return "?";}
        constexpr uint64_t AddWaitMs=8000;
    }
    bool Runtime::caseLog(const std::string& kind,uint64_t now,uint64_t everyMs){
        auto& at=caseLogAt[kind];if(at&&now-at<everyMs)return false;at=now;return true;}
    void Runtime::tickCaseLedger(uint64_t now){
        using namespace mod::caseledger;
        if(!config.caseLedger||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!caseCourier){
#ifndef MOD_FAKE_NETWORK
            if(!cargoCreate||!cargoGive||!cargoDelete||!cargoManagerSlot){
                if(!caseUnavailableNoted){caseUnavailableNoted=true;note("CASES unavailable: the game's cargo calls were not found\n");}
                return;}
            caseRecords=[this](bool full){
                uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::vector<mod::cargo::Record>{};
                auto r=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,full?mod::cargo::MaxRecords:caseLimit);if(full&&!r.empty())caseLimit=mod::cargo::scanLimit(r);
                return r;};
            caseMake=[this](uint32_t hash,const std::array<double,3>& p){mod::puppet::Transform t;t.position=p;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(hash,t);};
            caseAdd=[this](uint32_t hash){cargoGive(hash);};
            caseRemove=[this](uint32_t index){cargoDelete(index);};
            caseMakeUnit=[this](const mod::caseledger::Action& a,const std::array<double,3>& at){
                needOrderCaseCreate();if(!orderCaseCreate)return false;
                mod::orderload::Case c;c.tag.mission=a.mission;c.tag.unit=uint8_t(a.unit);c.tag.type=a.type;c.tag.flags=a.flags;c.tag.item=a.item;
                c.tag.life[0]=a.life[0];c.tag.life[1]=a.life[1];c.name=a.hash;c.id=mod::orderload::handle(a.mission,uint8_t(a.unit));
                c.position=at;c.rotation={1,0,0,0,1,0,0,0,1};return orderCaseCreate(c);};
            caseVeto=[this](uint32_t index,uint64_t slot,bool on){
                // The game's candidate scans (E, grab, the cargo menu) skip a record with +204 bit 31 (research H4b, live
                // 2026-12-02). Written in place on the game thread, only to the record that still has this handle.
                if(index>=mod::cargo::MaxRecords)return false;
                uint64_t manager=0,vtable=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager||!sampler->read(manager,&vtable,8)||vtable!=cargoManagerVtable)return false;
                uint64_t handle=0,item=0;
                if(!mod::cargo::readRecordField(*sampler,manager,index,0x18,&handle,8)||!mod::cargo::readRecordField(*sampler,manager,index,0x28,&item,8)||handle!=slot||!item)return false;
#ifdef _WIN32
                auto* flags=reinterpret_cast<uint32_t*>(manager+0x20+uint64_t(0x240)*index+0x204);
                *flags=on?(*flags|0x80000000u):(*flags&0x7fffffffu);
                return true;
#else
                return false;
#endif
            };
#else
            caseRecords=[this](bool){return fakeLedger;};
            caseMake=[this](uint32_t hash,const std::array<double,3>& p){
                mod::cargo::Record r;r.slot=fakeLedgerSlot+=0x10;r.index=fakeLedgerNext++;r.hash=hash;r.position=p;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;fakeLedger.push_back(r);};
            caseAdd=[this](uint32_t hash){
                mod::cargo::Record r;r.slot=fakeLedgerSlot+=0x10;r.index=fakeLedgerNext++;r.hash=hash;r.position=swapAxes(cache.local.position);r.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;fakeLedger.push_back(r);};
            caseRemove=[this](uint32_t index){for(auto it=fakeLedger.begin();it!=fakeLedger.end();++it)if(it->index==index){fakeLedger.erase(it);break;}};
            caseMakeUnit=[this](const mod::caseledger::Action& a,const std::array<double,3>& at){
                mod::cargo::Record r;r.slot=fakeLedgerSlot+=0x10;r.index=fakeLedgerNext++;r.hash=a.hash;r.position=at;r.state=uint32_t(mod::cargo::InWorld)<<8|5;
                r.mission=a.mission;r.unit=uint8_t(a.unit);r.item=a.item;r.type=a.type;r.flags=1u<<20;fakeLedger.push_back(r);return true;};
            caseVeto=[this](uint32_t index,uint64_t slot,bool on){for(auto& r:fakeLedger)if(r.index==index&&r.slot==slot){r.flags=on?(r.flags|0x80000000u):(r.flags&0x7fffffffu);return true;}return false;};
#endif
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+"/coop/cases",token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            caseCore=std::make_unique<Core>();
            caseCourier=std::make_unique<Courier>(
                [=](const std::string& query){auto r=mod::strand::get(address,port,target+query,token,mod::strand::ConnectMs);return Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("CASES on: cargo is shared through the server's case ledger (group_cargo's sharing is off for this porter)\n");
        }
        // The answers and feeds that came in since the last tick, whatever the game is doing.
        for(auto& a:caseCourier->answers()){
            auto sent=caseSent.find(a.tag);CaseSent what;if(sent!=caseSent.end()){what=sent->second;caseSent.erase(sent);}
            ++caseCount.sent;
            const std::string line=std::string(opName(what.op));
            if(what.op==Op::Hello){
                auto h=parseHello(a.status,a.body);
                for(auto& x:h.answers)if(x.hasCase&&x.c.where=="porter"&&!x.c.holder.empty())caseAccount=x.c.holder;
                note(("CASES hello answered: status "+std::to_string(a.status)+", "+std::to_string(h.answers.size())+" answers\n").c_str());}
            else{
                auto r=parseReply(a.status,a.body);
                // This porter's account on the server is not told to the mod: it is what the server says of him in an answer
                // that succeeded (the owner of a case he made, the holder after his take, the lease after his reserve).
                if(r.ok){
                    if(what.op==Op::Make&&!r.c.owner.empty()&&!(r.existing&&r.c.unit>=0))caseAccount=r.c.owner;   // not the owner of a unit another game made
                    else if(what.op==Op::Take&&!r.c.holder.empty())caseAccount=r.c.holder;
                    else if(what.op==Op::Reserve&&!r.c.lease.empty())caseAccount=r.c.lease;}
                const bool chatty=what.op==Op::Reserve||what.op==Op::Release||what.op==Op::Life;
                if(a.status!=200||!chatty||caseLog(line+what.id,now,10000))
                    note(("CASES "+line+" "+what.id+" -> status "+std::to_string(a.status)+(r.code.empty()?"":" ("+r.code+")")+(a.status==200?std::string():": "+a.body.substr(0,160))+"\n").c_str());}
            caseCore->reply(a.tag,a.status,a.body,now);}
        for(auto& f:caseCourier->feeds()){
            ++caseCount.fed;
            if(!caseFeedNoted&&f.feed.read){caseFeedNoted=true;note(("CASES the server lists "+std::to_string(f.feed.cases.size())+" cases near this porter"+(f.feed.on?"":" (cargo is off there)")+"\n").c_str());}
            caseCore->feed(f.feed,now);}
        // Nothing is done to the game while it is not in play.
        if(!cache.available||cache.gated||inEvent)return;
        if(now-caseReadAt<250)return;
        caseReadAt=now;
        const bool full=!caseFullAt||now-caseFullAt>=mod::activeTimers().cargoFullScanMs;if(full)caseFullAt=now;
#ifndef MOD_FAKE_NETWORK
        {auto anchor=anchorNow();if(!anchor.entity||!anchor.pose.available)return;}
#endif
        Tick in;in.records=caseRecords(full);
#ifndef MOD_FAKE_NETWORK
        if(in.records.empty())return;
#endif
        for(auto& r:in.records)r.position=swapAxes(r.position);
#ifdef MOD_FAKE_NETWORK
        in.missions=fakeMissions;
#else
        in.missions=caseMissions;
#endif
        for(auto& [m,x]:in.missions)x.destination=swapAxes(x.destination);
        {std::string line;for(auto& [m,x]:in.missions){line+=" "+std::to_string(m)+"("+std::to_string(x.delivered.size())+" delivered"+(x.hasDestination?", destination known":"")+")";}
         if(line!=caseMissionsNoted){caseMissionsNoted=line;note(("CASES orders under way:"+(line.empty()?std::string(" none"):line)+"\n").c_str());}}
        in.porter=cache.local.position;in.porterKnown=true;in.area=int64_t(gameArea);in.account=caseAccount;in.now=now;
#ifdef MOD_FAKE_NETWORK
        in.menu=Menu::Closed;   // the fake porter has no cargo menu: a pick-up is reported at once
#else
        in.menu=Menu::Unknown;  // the runtime does not read the cargo menu yet: the core's 0.5 m walk rule
#endif
        caseCourier->place(in.area,in.porter[0],in.porter[2]);
        // An item given to the porter that no record shows after 8 s: put on the ground at his feet instead.
        for(auto it=caseGives.begin();it!=caseGives.end();){
            bool seen=false;for(auto& r:in.records)if(caseCore->caseOf(r.slot)==it->id)seen=true;
            if(seen){it=caseGives.erase(it);continue;}
            if(now-it->at>=AddWaitMs){++caseCount.failed;note(("CASES no record of "+it->id+" appeared after 8 s: set down at his feet\n").c_str());caseCore->addFailed(it->id,now);it=caseGives.erase(it);continue;}
            ++it;}
        auto out=caseCore->tick(in);
        for(auto& q:out.requests){
            caseSent[q.tag]={q.op,q.id};
            if(q.op==Op::Hello)note(("CASES hello sent: "+std::to_string(q.held.size())+" carried items\n").c_str());}
        caseCourier->send(std::move(out.requests));
        for(auto& a:out.actions){
            std::ostringstream o;
            switch(a.kind){
            case Action::Create:{
                const auto at=a.atFeet?swapAxes(in.porter):swapAxes(a.at);
                if(a.unit>=0){if(!caseMakeUnit||!caseMakeUnit(a,at)){++caseCount.failed;note(("CASES create "+a.id+" refused by the game's order cargo creator\n").c_str());break;}}
                else caseMake(a.hash,at);
                ++caseCount.created;
                o<<"CASES create "<<a.id<<" item "<<a.hash<<" at "<<at[0]<<","<<at[1]<<","<<at[2]<<(a.atFeet?" (his feet)":"")<<(a.unit>=0?" (unit of its order)":"")<<"\n";note(o.str().c_str());break;}
            case Action::Arrive:{
                const auto at=swapAxes(a.at);
#ifndef MOD_MUTANT_CASES_WIRE_NO_ARRIVE
                if(!caseMakeUnit||!caseMakeUnit(a,at)){++caseCount.failed;note(("CASES arrive "+a.id+" refused by the game's order cargo creator\n").c_str());break;}
#endif
                ++caseCount.arrived;
                o<<"CASES arrive "<<a.id<<" at "<<at[0]<<","<<at[1]<<","<<at[2]<<": the group delivered it, this game's copy waits at the destination\n";note(o.str().c_str());break;}
            case Action::AddToPorter:
                caseAdd(a.hash);++caseCount.added;caseGives.push_back({a.id,a.hash,now});
                o<<"CASES add "<<a.id<<" item "<<a.hash<<" to his load\n";note(o.str().c_str());break;
            case Action::Delete:
#ifndef MOD_MUTANT_CASES_WIRE_NO_DELETE
                caseRemove(a.index);
#endif
                ++caseCount.deleted;
                if(caseLog("delete"+std::to_string(a.slot),now,5000)){o<<"CASES delete record "<<a.index<<" item "<<a.hash<<"\n";note(o.str().c_str());}
                break;
            case Action::Veto:
#ifndef MOD_MUTANT_CASES_WIRE_NO_VETO
                if(caseVeto(a.index,a.slot,a.on)){++caseCount.vetoes;
                    if(caseLog("veto"+std::to_string(a.slot),now,5000)){o<<"CASES veto record "<<a.index<<(a.on?" on":" off")<<"\n";note(o.str().c_str());}}
                else if(caseLog("vetomiss",now,5000))note("CASES veto not applied: the record changed\n");
#endif
                break;
            default:
                ++caseCount.unapplied;
                if(caseLog(std::string("unapplied")+kindName(a.kind),now,5000))note((std::string("CASES ")+kindName(a.kind)+" not applied (unverified)\n").c_str());
                break;}}
        for(auto& n:out.notices){
            ++caseCount.notices;note(("CASES notice: "+n+"\n").c_str());
            handoverLines.push_back(std::u16string(n.begin(),n.end()));}
    }
#ifdef MOD_FAKE_NETWORK
    // The fake world's cargo (mod_test_cases): "add HASH ground X Y Z" (game axes), "add HASH carried", "pick HASH" (the
    // nearest one on the ground goes onto the porter), "drop HASH" (a carried one onto the ground at his feet), "reload"
    // (every record gets a new slot handle: a load), "clear".
    int Runtime::fakeLedgerCommand(const std::string& text){
        std::istringstream in(text);std::string verb;in>>verb;
        const auto here=swapAxes(cache.local.position);
        // A record with a mission and unit is a unit of an order (the game's story cargo: kind 5, the order's tag in its fields).
        auto fresh=[&](uint32_t hash,uint8_t where,const std::array<double,3>& at,uint64_t mission=0,int unit=-1){
            mod::cargo::Record r;r.slot=fakeLedgerSlot+=0x10;r.index=fakeLedgerNext++;r.hash=hash;r.position=at;r.state=uint32_t(where)<<8|(unit>=0?5:mod::cargo::SharedKind);
            if(unit>=0){r.mission=mission;r.unit=uint8_t(unit);r.item=5;r.type=1;r.flags=1u<<20;}
            fakeLedger.push_back(r);};
        if(verb=="add"){
            uint32_t hash=0;std::string where;in>>hash>>where;if(!hash)return 0;
            std::array<double,3> at=here;if(where!="carried"){in>>at[0]>>at[1]>>at[2];if(where!="ground"||in.fail())return 0;}
            uint64_t mission=0;int unit=-1;if(in>>mission>>unit){if(!mission||unit<0||unit>63)return 0;}else{mission=0;unit=-1;}
            fresh(hash,where=="carried"?mod::cargo::OnPorter:mod::cargo::InWorld,at,mission,unit);return 1;}
        // "order M open|close|deliver U|dest X Y Z": the fake game's order M under way (a row open), a row of it handed in, its destination.
        if(verb=="order"){
            uint64_t m=0;std::string what;in>>m>>what;if(!m)return 0;
            if(what=="open"){fakeMissions[m];return 1;}
            if(what=="close")return fakeMissions.erase(m)?1:0;
            if(!fakeMissions.count(m))return 0;
            if(what=="deliver"){int u=-1;in>>u;if(u<0||u>63)return 0;fakeMissions[m].delivered.insert(uint8_t(u));return 1;}
            if(what=="dest"){std::array<double,3> at{};in>>at[0]>>at[1]>>at[2];if(in.fail())return 0;fakeMissions[m].hasDestination=true;fakeMissions[m].destination=at;return 1;}
            return 0;}
        // "remove HASH": the game takes the record (a hand-in at its terminal).
        if(verb=="remove"){uint32_t hash=0;in>>hash;size_t before=fakeLedger.size();
            fakeLedger.erase(std::remove_if(fakeLedger.begin(),fakeLedger.end(),[&](const mod::cargo::Record& r){return r.hash==hash;}),fakeLedger.end());return fakeLedger.size()<before?1:0;}
        if(verb=="pick"||verb=="drop"){
            uint32_t hash=0;in>>hash;
            mod::cargo::Record* best=nullptr;double bd=1e18;
            for(auto& r:fakeLedger){
                if(r.hash!=hash)continue;
                const bool want=verb=="pick"?mod::cargo::location(r)==mod::cargo::InWorld&&!(r.flags&0x80000000u):mod::cargo::location(r)==mod::cargo::OnPorter;if(!want)continue;
                const double d=std::hypot(r.position[0]-here[0],r.position[1]-here[1],r.position[2]-here[2]);if(d<bd){bd=d;best=&r;}}
            if(!best)return 0;
            best->state=uint32_t(verb=="pick"?mod::cargo::OnPorter:mod::cargo::InWorld)<<8|(best->state&0xff);best->position=here;return 1;}
        if(verb=="reload"){for(auto& r:fakeLedger)r.slot=fakeLedgerSlot+=0x10;return 1;}
        if(verb=="clear"){fakeLedger.clear();return 1;}
        return 0;
    }
#endif
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
