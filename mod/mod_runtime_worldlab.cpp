// The shared world cargo lab readers on the game thread (worldlab.h; docs/design/world-cargo.md, "Live checks"): the game's
// memory goes in, log lines come out. Refused in a release build and without puppet_probe. The only write is the W4 tag.
#include "codepins.h"
#include "worldcargo.h"
#include "image.h"
#include "runtime.h"
#include "crystals.h"
#include "baggagegate.h"
#include "vehicleload.h"
#include <cstring>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::runWorldLab(const mod::worldlab::Command& c,bool gameContext){
        namespace wl=mod::worldlab;
        bool release=false;
#ifdef COOP_RELEASE
        release=true;
#endif
        if(const char* why=wl::refusal(config.puppetProbe&&!cargoCommand.empty(),release);*why){note((std::string("WCARGO refused: ")+why+"\n").c_str());return;}
        if(!sampler){note("WCARGO refused: no game memory\n");return;}
        const wl::Log log=[this](const std::string& line){note(line.c_str());};
        uint64_t manager=0;if(cargoManagerSlot)sampler->read(cargoManagerSlot,&manager,8);
        switch(c.verb){
            case wl::Command::Verb::Census:{
                const auto anchor=anchorNow();std::optional<std::array<double,3>> porter;if(anchor.pose.available)porter=anchor.pose.position;
                wl::census(*sampler,manager,cargoManagerVtable,c,porter,log);break;}
            case wl::Command::Verb::Mule:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                const auto raw=censusNow().mules(*sampler);const auto ms=mod::mulecargo::read(*sampler,raw);
                // Why a MULE is left out: its locator UUID, the carrier id at +0xe58 and the name at +0xc, for the nearest few.
                {unsigned shown=0;for(auto& m:raw){if(shown>=8)break;uint32_t id=0,name=0;const bool okId=sampler->read(m.address+0xe58,&id,4),okName=sampler->read(m.address+0xc,&name,4);
                    std::ostringstream o;o<<"WCARGO row=muleraw n="<<raw.size()<<" kept="<<ms.size()<<" uuid="<<(mod::mulecargo::uuid(m.uuid).empty()?"none":mod::mulecargo::uuid(m.uuid))<<std::hex<<" actor=0x"<<m.address<<" e58="<<(okId?"0x":"?")<<id<<" name="<<(okName?"0x":"?")<<name<<std::dec<<" at="<<m.position[0]<<","<<m.position[1]<<","<<m.position[2]<<"\n";note(o.str().c_str());++shown;}
                 if(raw.empty())note("WCARGO row=muleraw n=0 (the MULE unit list is empty)\n");}
                wl::mules(*sampler,manager,cargoManagerVtable,c,porter,ms,log);break;}
            case wl::Command::Verb::Gather:{
                if(!gameContext){note("WCARGO row=gather refused: not on the game thread\n");break;}
                const auto raw=censusNow().mules(*sampler);const auto ms=mod::mulecargo::read(*sampler,raw);
                // The game's take-baggage method of the MULE actor (0x2acc050, bool(actor, record)): bound only when its first bytes
                // are the pinned image's, as the other natives are (spawners.cpp check).
                const wl::Take take=[this](uint64_t actor,uint64_t record)->std::optional<bool>{
#ifdef _WIN32
                    if(!mod::worldcargo::muleTakeDiffers(*sampler).empty()){
                        note("WCARGO row=gather refused: the MULE take-baggage method 0x2acc050 differs from the pinned image\n");return std::nullopt;}
                    return reinterpret_cast<bool(*)(uint64_t,uint64_t)>(sampler->base+wl::MuleTakeRva)(actor,record);
#else
                    (void)actor;(void)record;return std::nullopt;
#endif
                };
                wl::gather(*sampler,manager,cargoManagerVtable,c,ms,take,log);break;}
            case wl::Command::Verb::Take:{
                if(!gameContext){note("WCARGO row=take refused: not on the game thread\n");break;}
                const auto a=anchorNow();
                const auto port=wl::porterBack(*sampler,a.entity);
                // The game's own calls, each bound only when its first bytes are the pinned image's (as the other natives are).
                wl::Move mv;
#ifdef _WIN32
                // The fit test runs under the cargo manager's lock, entered and left as vehicleload does for the running build
                // (vehicleload::cargoLock: the pinned build's thunks 0x1a03f20 / 0x1943a30, the Xbox build's import slots).
                const mod::vehicleload::CargoLockFns lock=mod::vehicleload::cargoLock(*sampler);
                if(lock.enter&&mod::worldcargo::carrierCallsDiffer(*sampler).empty()&&mod::codepins::check(*sampler,wl::fitCode()).empty()){
                    const mod::ImageBase base=sampler->base;
                    mv.fits=[base,lock](uint64_t record,uint64_t slot){
                        using Fits=bool(*)(uint64_t,uint64_t);
                        lock.enter(base+mod::vehicleload::CargoLock);
                        const bool ok=reinterpret_cast<Fits>(base+wl::FitRva)(record,slot);
                        lock.leave(base+mod::vehicleload::CargoLock);
                        return ok;};
                    mv.remove=[base](uint64_t carrier,uint64_t record,uint8_t slotType){
                        reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t,uint64_t)>(base+wl::RemoveRva)(carrier,record,slotType,1,0);};
                    mv.add=[base](uint64_t carrier,uint8_t slotType,uint64_t record){
                        return reinterpret_cast<uint8_t(*)(uint64_t,uint32_t,uint64_t,int32_t,uint8_t)>(base+wl::AddRva)(carrier,slotType,record,1,1)!=0;};
                }else note("WCARGO row=take refused: a native of the remove/add/fit chain differs from the pinned image\n");
#endif
                wl::take(*sampler,manager,cargoManagerVtable,c,port,mv,log);break;}
            case wl::Command::Verb::PostCheck:{
                // The game's can-move check (through the baggage gate's detour when it is in) for an empty list into the post slot.
                wl::PostCheck pc;pc.gated=mod::baggagegate::installed();pc.postsHeld=mod::baggagegate::postsHeld();
                pc.refused=[]{return mod::baggagegate::counts().refused;};
#ifdef _WIN32
                // Gated: our jump is over the entry (the gate checked its bytes first); not gated: only when they are the pinned image's.
                if(gameContext&&(pc.gated||mod::codepins::check(*sampler,mod::baggagegate::pins()).empty())){
                    const mod::ImageBase base=sampler->base;
                    pc.check=[base](uint64_t slot)->std::optional<std::pair<uint8_t,uint32_t>>{
                        alignas(16) uint8_t list[64]{},extra[64]{};   // an empty list (count 0): the game's check answers at once
                        volatile uint32_t* reason=reinterpret_cast<volatile uint32_t*>(base+mod::baggagegate::Reason);   // read only: the game's
                        const auto r=reinterpret_cast<uint64_t(*)(void*,void*,void*)>(base+mod::baggagegate::Check)(list,reinterpret_cast<void*>(slot),extra);
                        return std::make_pair(uint8_t(r&0xff),uint32_t(*reason));};
                }
#endif
                wl::postCheck(*sampler,manager,cargoManagerVtable,c,pc,log);break;}
            case wl::Command::Verb::Posts:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                wl::posts(*sampler,manager,cargoManagerVtable,c,porter,log);break;}
            case wl::Command::Verb::Lockers:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                wl::lockers(*sampler,manager,cargoManagerVtable,c,porter,log);break;}
            case wl::Command::Verb::Body:wl::body(*sampler,manager,cargoManagerVtable,anchorNow().entity,log);break;
            case wl::Command::Verb::Into:{
                if(!gameContext){note("WCARGO row=into refused: not on the game thread\n");break;}
                uint64_t handle=0;std::string why;if(!mod::cargo::readRecordField(*sampler,manager,c.index,mod::game::DSBaggage2::Handle,&handle,8)||!handle){note("WCARGO row=into refused: no such record\n");break;}
                const auto sam=c.construction?std::nullopt:mod::worldpost::onSam(*sampler,anchorNow().entity);
                why=c.construction?intoHolder(c.index,handle,c.construction,uint8_t(c.slot),mod::worldpost::points(*sampler,nullptr,mod::worldpost::CarrierTerminal)):sam?intoHolder(c.index,handle,0,uint8_t(c.slot),{*sam}):std::string("Sam's carrier is not readable");
                note(("WCARGO row=into i="+std::to_string(c.index)+" construction="+std::to_string(c.construction)+" slot="+std::to_string(c.slot)+": "+(why.empty()?std::string("in it"):why)+"\n").c_str());break;}
            case wl::Command::Verb::Crystals:{const auto a=anchorNow();std::optional<std::array<double,3>> porter;if(a.pose.available)porter=a.pose.position;
                mod::crystals::report(mod::crystals::read(*sampler,sampler->base),c.radius,porter,sampler->base,log);break;}
            case wl::Command::Verb::Gen:wl::generators(*sampler,manager,cargoManagerVtable,c,log);break;
            case wl::Command::Verb::Counter:wl::counter(*sampler,log);break;
            case wl::Command::Verb::MuleFix:{
                // The MULE's carried category 4/5 record, found the way the ledger finds it (the tracker's uuid association).
                if(!manager){note("WCARGO refused: cargo manager unreadable\n");break;}
                auto records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords);
                const auto mules=mod::mulecargo::read(*sampler,censusNow().mules(*sampler));
                mod::mulecargo::Tracker tracker;tracker.annotate(records,mules,{});
                const mod::cargo::Record* found=nullptr;
                for(auto& r:records)if(r.mule==c.uuid&&(r.type==4||r.type==5)&&mod::cargo::location(r)==mod::cargo::OnPorter&&r.carrier==8){found=&r;break;}
                if(!found){note(("WCARGO mulefix: no carried category 4/5 record for MULE "+c.uuid+"\n").c_str());break;}
                mod::mulecargo::Replacement r;r.id="m"+c.uuid+".lab";r.index=found->index;r.handle=found->slot;r.carrier=found->carrierId;r.hash=c.hash;
                r.oldHash=found->hash;r.amount=c.amount?float(*c.amount):found->amount;r.friendly=found->type==5;
                note(("WCARGO mulefix: replacing the category "+std::to_string(unsigned(found->type))+" record i="+std::to_string(found->index)+" (item "+std::to_string(found->hash)+") of MULE "+c.uuid+" with "+std::to_string(c.hash)+"\n").c_str());
                mod::puppet::nativeMuleCargoReplace(*sampler,cargoManagerSlot,cargoManagerVtable,r,[this](const char* s){note(s);});
                muleFixDump(c.uuid,"now");muleFixUuid=c.uuid;muleFixLogAt=mod::nowMs()+2000;break;}
            case wl::Command::Verb::Tag:
            case wl::Command::Verb::Untag:{
                // The game's own memory, after the record was read through the guarded sampler (the same write `field` does).
                const wl::Writer write=[](uint64_t address,const void* bytes,size_t n){
#ifdef _WIN32
                    std::memcpy(reinterpret_cast<void*>(address),bytes,n);return true;
#else
                    (void)address;(void)bytes;(void)n;return false;
#endif
                };
                worldTagger.tag(*sampler,manager,cargoManagerVtable,c,write,log);break;}
        }
    }
    void Runtime::muleFixDump(const std::string& uuid,const char* when){
        namespace wl=mod::worldlab;
        uint64_t manager=0;if(!sampler||!cargoManagerSlot||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return;
        auto records=mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords);
        const auto mules=mod::mulecargo::read(*sampler,censusNow().mules(*sampler));
        mod::mulecargo::Tracker tracker;tracker.annotate(records,mules,{});
        wl::muleFixRows(records,uuid,when,[this](const std::string& line){note(line.c_str());});
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
