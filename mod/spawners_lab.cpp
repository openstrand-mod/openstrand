#include "spawners.h"
#include "image.h"
#include "codepatch.h"
#include "census.h"
#include "bodypool.h"
#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include "enemy_poses.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "spawners_internal.h"
namespace mod::spawners {
using namespace detail;
// ---- Mission scene facts ----
bool sceneFact(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const FactApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN scenefact refused: "+why+"\n");return false;};
    if(c.verb!=Verb::SceneFact||!c.address)return refuse("not a scene fact command");
#ifndef MUTANT_SPAWNERS_SCENE_VTABLE
    if(rvaOf(s,base,c.address)!=MissionSceneVtable)return refuse(hex(c.address)+" is not a DSMissionSceneResource (vtable "+hex(rvaOf(s,base,c.address))+")");
#endif
    const uint64_t fact=get<uint64_t>(s,c.address+ActivationFact);
#ifndef MUTANT_SPAWNERS_SCENE_FACT
    if(!fact||rvaOf(s,base,fact)!=BooleanFactVtable)return refuse("its activation fact "+hex(fact)+" is not a BooleanFact");
#endif
    const std::array<uint8_t,16> scene=uuidAt(s,c.address+MissionScene),id=uuidAt(s,fact+game::DSCatcherTerritoryLocator::UUID);
    std::ostringstream o;o<<std::hex<<std::setfill('0');for(auto b:scene)o<<std::setw(2)<<int(b);
    std::ostringstream f;f<<std::hex<<std::setfill('0');for(auto b:id)f<<std::setw(2)<<int(b);
    const bool before=api.get(fact);
    log("SPAWN scenefact "+hex(c.address)+": scene "+o.str()+", activation fact "+hex(fact)+" uuid "+f.str()+" is "+(before?"1":"0")+"\n");
    if(c.mode==2)return true;
    api.set(fact,c.mode==1);
    log("SPAWN scenefact "+hex(c.address)+": set to "+std::to_string(c.mode)+", reads "+(api.get(fact)?"1":"0")+" now\n");
    return true;
}

// ---- The mission start check ----
MissionVerdict missionCheck(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const MissionApi& api,const Log& log){
    MissionVerdict v;const uint32_t id=uint32_t(c.address);const bool flag=c.mode==1;
    const std::string head="SPAWN missioncheck "+std::to_string(id)+" flag "+std::to_string(int(flag))+": ";
    if(c.verb!=Verb::MissionCheck||!get<uint64_t>(s,base+game::DSMissionSystem::Slot)){log(head+"refused: no mission system\n");return v;}
    const uint64_t rec=api.lookup(id);v.found=rec!=0;
    if(!rec){log(head+"no record (0x333b210)\n");v.canStart=api.canStart(id,flag);log(head+"the game's check says "+(v.canStart?"yes":"no")+"\n");return v;}
    const uint64_t res=get<uint64_t>(s,rec);const uint64_t r38=get<uint64_t>(s,rec+0x38);
    v.kind=res?get<uint8_t>(s,res+0x46):2;
    // Kind 0 skips the running-kind refusal for the replay ids (0x33cb020) and, for 320/500/615/630 (0x33cfa10), when
    // rec+0x2a is 4; the refusal itself depends on what 0x3355ee0 / 0x3355cb0 gather (not read).
    const bool listed=(id==320||id==500||id==615||id==630),replay=api.replayId?api.replayId(id):false;const uint8_t r2a=get<uint8_t>(s,rec+0x2a);
    v.kindGated=!flag&&(v.kind<=3||v.kind==5)&&!(v.kind==0&&((listed&&r2a==4)||(!listed&&replay)));
    const uint16_t r44=res?get<uint16_t>(s,res+0x44):0;const uint8_t r48=res?get<uint8_t>(s,res+0x48):0;const uint32_t r74=res?get<uint32_t>(s,res+0x74):0;
    const unsigned low=res?(r48<16?1u<<r48:0u):1u;
    const bool bit7=res?((r74>>7)&1):((r38>>62)&1),bit12=res?((r74>>12)&1):((r38>>61)&1);
    // 0x33b0d8e: jb (kind < 2) and je (+0x44 == 4) both go to the allowed branch (mc1 logged the inverse).
#ifdef MUTANT_SPAWNERS_MISSION_RULE
    v.allowed=(res&&v.kind>=2&&r44!=4)||(flag?(low&1)!=0:(bit7||(low&3)!=0||bit12));
#else
    v.allowed=(res&&(v.kind<2||r44==4))||(flag?(low&1)!=0:(bit7||(low&3)!=0||bit12));
#endif
    const uint64_t r8=get<uint64_t>(s,rec+0x8);
    if(r8){const uint64_t x=get<uint64_t>(s,r8+0x10);v.versionValue=x?get<uint16_t>(s,x+0x2c):0;v.version=v.versionValue==1;}else v.version=true;
    v.busy=api.busy(id);v.canStart=api.canStart(id,flag);
    // ms1: started from the world, the id stayed "running or queued" with fact 12 0: where it stands. The start (0x33b80a0)
    // queues {id, u8 1, u8 flags} (16 bytes) at S+0x814f0 (count, +8 data), or at S+0x81530 while the porter is in a
    // facility whose +0xa9 bit 0 is set (and *(image+0x7c0d6c0)+0x58 bit 0); running ones are at S+0x81500 (16 bytes).
    const uint64_t S=get<uint64_t>(s,base+game::DSMissionSystem::Slot);
    auto where=[&](uint64_t list)->std::string{
        const int32_t n=get<int32_t>(s,S+list);const uint64_t data=get<uint64_t>(s,S+list+8);
        for(int32_t i=0;i<n&&i<512&&data;++i)if(get<uint64_t>(s,data+16*uint64_t(i))==id){
            std::ostringstream o;o<<"at "<<i<<"/"<<n<<" (+8 "<<int(get<uint8_t>(s,data+16*uint64_t(i)+8))<<", +9 "<<hex(get<uint8_t>(s,data+16*uint64_t(i)+9))<<")";return o.str();}
        return "no ("+std::to_string(n)+" listed)";};
    log(head+"running list "+where(0x81500)+", queue "+where(0x814f0)+", deferred list "+where(0x81530)+"\n");
    std::ostringstream o;o<<head<<"record "<<hex(rec)<<", resource "<<hex(res)<<", kind "<<v.kind<<(v.kindGated?" (refused while a mission of this kind runs)":"")
     <<", +0x44 "<<r44<<", +0x48 "<<int(r48)<<", +0x74 "<<hex(r74)<<", rec+0x38 "<<hex(r38)<<", rec+0x28 "<<int(get<uint8_t>(s,rec+0x28))<<", +0x29 "<<int(get<uint8_t>(s,rec+0x29))
     <<", +0x2a "<<int(r2a)<<", +0x2c "<<get<uint16_t>(s,rec+0x2c)<<", +0x30 "<<hex(get<uint32_t>(s,rec+0x30))<<", replay id "<<(replay?"yes":"no")
     <<"; flags rule "<<(v.allowed?"passes":"REFUSES")<<", version "<<v.versionValue<<(v.version?" (ok)":" (REFUSES: not 1)")<<", running or queued "<<(v.busy?"YES (refuses)":"no")
     <<"; the game's check says "<<(v.canStart?"yes":"no")<<"\n";
    log(o.str());
    return v;
}

namespace detail {
std::string recordText(const discovery::Sampler& s,uint64_t rec){
    std::ostringstream o;o<<"rec+0x28 "<<int(get<uint8_t>(s,rec+0x28))<<", +0x29 "<<int(get<uint8_t>(s,rec+0x29))<<", +0x2a "<<int(get<uint8_t>(s,rec+0x2a))
     <<", +0x2c "<<get<uint16_t>(s,rec+0x2c)<<", +0x30 "<<hex(get<uint32_t>(s,rec+0x30));return o.str();}
}
bool missionStart(const discovery::Sampler& s,mod::ImageBase base,const Command& c,const MissionApi& api,const Log& log){
    const uint32_t id=uint32_t(c.address);const std::string head="SPAWN missionstart "+std::to_string(id)+": ";
    auto refuse=[&](const std::string& why){log(head+"refused: "+why+"\n");return false;};
    if(c.verb!=Verb::MissionStart)return refuse("not a mission start");
    if(!get<uint64_t>(s,base+game::DSMissionSystem::Slot))return refuse("no mission system");
#ifndef MUTANT_SPAWNERS_MISSION_REPLAY
    if(!api.replayId(id))return refuse("not one of the Boss Battle replay ids (0x33cb020)");
#endif
    if(api.replayRuns()==1)return refuse("a boss replay runs already (fact 12)");
    const uint64_t rec=api.lookup(id);if(!rec)return refuse("no mission record for it in this save (0x333b210)");
#ifndef MUTANT_SPAWNERS_MISSION_CHECK
    if(!api.canStart(id,false))return refuse("the game's start check (0x33b0bc0) says no; missioncheck "+std::to_string(id)+" names the part");
#endif
    log(head+"record "+hex(rec)+" before the reset: "+recordText(s,rec)+"\n");
    api.reset(rec);
    log(head+"after the record reset (0x3348020): "+recordText(s,rec)+"; the check says "+(api.canStart(id,false)?"yes":"no")+"\n");
    api.start(id);
    log(head+"started (0x33b80a0(S, id, 0, 0)): "+recordText(s,rec)+", running or queued "+(api.busy(id)?"yes":"no")+", fact 12 "+std::to_string(api.replayRuns())+"\n");
    return true;
}

// ---- Weapon parameters of a kept unit: shared by the warrior and the Higgs commands ----
namespace detail {
bool weaponHeld(const KeptWarrior& k,uint64_t object){return std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==object;});}
// One reference on a counted engine object, read back; false when it is not one or the count did not move.
bool weaponHold(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,uint64_t object,const std::string& what){
    if(weaponHeld(k,object))return true;
    if(!imageObject(s,base,object)||!refs(s,object)||!api.addRef)return false;
    const uint32_t before=refs(s,object);
#ifndef MUTANT_WARRIOR_WEAPON_KEEP_REF
    api.addRef(object);
#endif
    if(refs(s,object)!=before+1)return false;
    k.held.push_back({object,rvaOf(s,base,object),what});return true;
}
// The references of owner at these offsets, and those of an array of references: each held and its slot recorded.
uint32_t weaponRefs(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,uint64_t owner,const std::string& what,std::initializer_list<uint64_t> offsets,std::initializer_list<uint64_t> arrays){
    uint32_t n=0;
    auto one=[&](uint64_t at,const std::string& name,uint64_t array,uint64_t data,uint32_t count,bool entity){
        const uint64_t object=get<uint64_t>(s,at);
        if(!object||!weaponHold(s,base,k,api,object,name))return;
        WarriorSlot l;l.owner=owner;l.at=at;l.object=object;l.what=name;l.array=array;l.arrayData=data;l.arrayCount=count;l.entity=entity;k.weaponSlots.push_back(l);++n;};
    for(const auto off:offsets)one(owner+off,what+"'s reference +"+hex(off),0,0,0,false);
    for(const auto array:arrays){uint32_t count=0;uint64_t data=0;
        if(!s.read(owner+array,&count,4)||!s.read(owner+array+8,&data,8)||!count||count>MaxComponents||!data)continue;
        for(uint32_t i=0;i<count;++i)one(data+8*uint64_t(i),what+"'s array +"+hex(array)+" element "+std::to_string(i),array,data,count,false);}
    return n;
}
uint32_t weaponCount(const std::vector<std::pair<uint16_t,uint64_t>>& table,uint64_t object){
    return uint32_t(std::count_if(table.begin(),table.end(),[&](const std::pair<uint16_t,uint64_t>& e){return e.second==object;}));
}
const std::vector<std::pair<uint16_t,uint64_t>>& weaponTableOf(const WeaponTables& t,const KeptWeapon& w){return w.projectile?t.projectiles:t.weapons;}
std::string weaponKind(const KeptWeapon& w){return std::string(w.projectile?"projectile parameter ":"weapon parameter ")+(w.projectile?hex(w.id):weaponText(w.id));}
}
void weaponsKeep(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const std::vector<uint8_t>& ids,const WarriorApi& api,const Log& log,const std::string& tag){
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    const auto t=weaponTables(s,base);
    if(!t.read){say("the weapon parameters are NOT held: "+t.why);return;}
    k.zeroAtKeep=weaponFind(t.weapons,0)!=0;
    say("weapon tables: "+std::to_string(t.weapons.size())+" weapon, "+std::to_string(t.magazines.size())+" magazine, "+std::to_string(t.projectiles.size())+" projectile, "+std::to_string(t.parts.size())+" parts, "+std::to_string(t.attacks.size())+" attack parameters");
    std::vector<uint8_t> done;
    for(const auto id:ids){
        if(std::find(done.begin(),done.end(),id)!=done.end())continue;
        done.push_back(id);
        const uint64_t parameter=weaponFind(t.weapons,id);const std::string what="weapon parameter "+weaponText(id);
        if(!parameter){say(what+": none in the table, nothing held");continue;}
        const uint32_t before=refs(s,parameter);
        if(!weaponHold(s,base,k,api,parameter,what)){say(what+" "+hex(parameter)+" is not a counted object or its reference was not verified: not held");continue;}
        if(std::none_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return w.object==parameter;}))k.weapons.push_back({parameter,id,false,false});
        // Its own references (texts, list item, entity resources, sounds, animation; the extra sounds array).
        uint32_t own=weaponRefs(s,base,k,api,parameter,what,{0x28,0x30,0x38,0x40,0x48,0x58,0x60,0x70,ParameterEntity,0xb8,0xc0,0xc8,0xd0,0xd8,0xe0,0xe8,ParameterInCase},{ParameterExSounds}),deep=0,projectiles=0;
        for(auto& l:k.weaponSlots)if(l.owner==parameter&&(l.at==parameter+ParameterEntity||l.at==parameter+ParameterInCase)){
            l.entity=true;const uint64_t entity=l.object;
            // What a weapon entity resource names: the EntityResource part, then DSWeaponEntityResource's own.
            deep+=weaponRefs(s,base,k,api,entity,what+"'s entity resource",{0x48,0x58,0x68},{EntityComponents});
            if(reflectedType(s,base,entity)==WeaponEntityType)deep+=weaponRefs(s,base,k,api,entity,what+"'s entity resource",{0x110,0x168,0x170,0x178,0x180,0x188,0x190,0x198},{0x100});}
        // The projectile parameters of its magazines come and go with a file as the weapon parameters do.
        const auto magazines=byteArray(s,parameter+ParameterMagazines),sub=byteArray(s,parameter+ParameterSubMagazines);
        if(magazines&&sub)for(const auto* list:{&*magazines,&*sub})for(const auto m:*list){
            const uint64_t magazine=weaponFind(t.magazines,m);uint8_t pid=0;
            if(!magazine||!s.read(magazine+MagazineProjectile,&pid,1))continue;
            const uint64_t projectile=weaponFind(t.projectiles,pid);const std::string name="projectile parameter "+hex(pid);
            if(!projectile||std::any_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return w.object==projectile;}))continue;
            if(!weaponHold(s,base,k,api,projectile,name))continue;
            k.weapons.push_back({projectile,pid,true,false});++projectiles;
            deep+=weaponRefs(s,base,k,api,projectile,name,{0x28,0x30,0x40,0x48,0x50,0x58,0x60,0x68,0x70},{});}
        const auto bad=weaponIncomplete(s,t,id);
        say(what+" "+hex(parameter)+" held, references "+std::to_string(before)+" -> "+std::to_string(refs(s,parameter))+"; "+std::to_string(own)+" of its references held, entity resource (+0x80) "+pointerField(s,parameter+ParameterEntity)
            +", "+std::to_string(projectiles)+" projectile parameter(s), "+std::to_string(deep)+" reference(s) one level down; "+(bad.empty()?std::string("complete"):"INCOMPLETE here: "+bad));}
}
std::string weaponsRestore(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,WeaponEntity mode,const Log& log,const std::string& tag){
    const bool entity=mode==WeaponEntity::Held;
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    if(k.weapons.empty())return {};
    auto t=weaponTables(s,base);
    if(!t.read)return "the weapon parameter tables are unreadable ("+t.why+"): nothing registered";
    // What the table lacks and the mod still holds as the object it kept.
    std::vector<KeptWeapon*> add;
    for(auto& w:k.weapons){
        if(!heldWarrior(s,base,k,w.object)){say(weaponKind(w)+" "+hex(w.object)+" is no longer the held object: not registered");continue;}
        const uint64_t now=weaponFind(weaponTableOf(t,w),w.id);
#ifndef MUTANT_WARRIOR_WEAPON_REGISTER_TWICE
        if(now){say(weaponKind(w)+": the table has "+(now==w.object?std::string("the held object"):"another object "+hex(now))+" ("+(w.registered&&now==w.object?"registered here before":"registered by the game")+"): nothing to register");continue;}
#else
        (void)now;
#endif
        add.push_back(&w);}
    auto adding=[&](uint64_t object){return std::any_of(add.begin(),add.end(),[&](const KeptWeapon* w){return w->object==object;});};
    // The recorded references. Entity resources of a parameter registered here are not used unless asked for:
    // the game makes no weapon entity while the reference is null (0x291af79), and reads a new entity's
    // resource stream untested when it is set (0x291b0b0).
    for(auto& l:k.weaponSlots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
#ifndef MUTANT_WARRIOR_WEAPON_ENTITY
        if(l.entity&&!entity&&adding(l.owner)){
            if(slot==SlotNow::Restorable){say(l.what+" (an entity resource) is null after the unload and stays null: no weapon entity is made (restore with the word entity to set it)");continue;}
            if(slot==SlotNow::Kept&&!l.set&&!l.taken&&api.poke){
                const uint64_t none=0;api.poke(l.at,&none,8);
                if(get<uint64_t>(s,l.at)){say(l.what+" (an entity resource) could not be taken out");continue;}
                l.taken=true;say(l.what+" (an entity resource) taken out of the parameter, its reference kept here: no weapon entity is made (the drop puts it back)");continue;}
            continue;}
#endif
        if(l.entity&&std::any_of(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.set&&x.set==now&&l.at==x.parameter+ParameterEntity;}))continue;   // the streamed object
        if(slot!=SlotNow::Restorable){if(slot!=SlotNow::Kept&&slot!=SlotNow::Gone)say(slotText(s,base,k,l)+": left alone");continue;}
        if(!api.poke||!api.addRef)continue;
        const uint32_t before=refs(s,l.object);
        api.poke(l.at,&l.object,8);api.addRef(l.object);
        const bool written=get<uint64_t>(s,l.at)==l.object,counted=refs(s,l.object)==before+1;
        if(!written||!counted){
            if(written&&!counted){const uint64_t none=0;api.poke(l.at,&none,8);}
            if(!written&&counted&&api.release)api.release(l.object);
            say(l.what+" could not be set to the held "+hex(l.object)+": left null");continue;}
        l.set=true;}
    {size_t set=0,null=0;for(const auto& l:k.weaponSlots){uint64_t now=0;if(l.set)++set;if(slotNow(s,base,k,l,now)==SlotNow::Restorable)++null;}
     say("weapon references: "+std::to_string(k.weaponSlots.size())+" recorded, "+std::to_string(set)+" set again by this command, "+std::to_string(null)+" null");}
    // The weapon entity resource of a parameter registered here: streamed again through a reference of the mod's
    // own, and the loaded object set into the parameter. Until it has loaded the parameter is not registered.
    bool waiting=false;
    if(mode==WeaponEntity::Stream)for(auto it=add.begin();it!=add.end();){
        auto& w=**it;
        if(w.projectile){++it;continue;}
        const auto slot=std::find_if(k.weaponSlots.begin(),k.weaponSlots.end(),[&](const WarriorSlot& l){return l.entity&&l.owner==w.object&&l.at==w.object+ParameterEntity;});
        auto wait=[&](const std::string& why){say(weaponKind(w)+" is NOT registered yet: "+why);it=add.erase(it);waiting=true;};
        if(slot==k.weaponSlots.end()){wait("no entity resource was held for it at the keep (a soldier's weapon needs one: weapon=0xNN instead)");continue;}
        auto stream=std::find_if(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.parameter==w.object;});
        if(stream==k.weaponStreams.end()){
            if(!heldWarrior(s,base,k,slot->object)){wait("its entity resource "+hex(slot->object)+" is no longer the held object");continue;}
            if(!api.streamOpen){wait("the stream natives are missing");continue;}
            const uint64_t ref=api.streamOpen(slot->object);
            if(!ref){wait("no stream could be opened for its entity resource "+hex(slot->object));continue;}
            k.weaponStreams.push_back({ref,w.object,slot->object,0});stream=k.weaponStreams.end()-1;
            say(weaponKind(w)+": entity resource "+hex(slot->object)+" requested again through a stream of its own (linked to the held object, level 7)");}
        const uint64_t loaded=streamLoaded(s,stream->ref);uint64_t now=0;
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_LOADED
        if(!loaded){wait("its entity resource has not streamed yet (the kept readout shows `stream loaded`; then restore again)");continue;}
        if(const auto bad=streamedBad(s,base,loaded,stream->held);!bad.empty()){wait("the streamed object "+entityText(s,base,loaded)+" cannot be used: "+bad);continue;}
#endif
        if(!s.read(slot->at,&now,8)||(now&&now!=loaded)){wait("its entity resource reference names "+hex(now)+": left alone");continue;}
        if(!now){
            if(!api.poke||!api.addRef){wait("the write natives are missing");continue;}
            const uint32_t before=refs(s,loaded);
            api.poke(slot->at,&loaded,8);api.addRef(loaded);
            if(get<uint64_t>(s,slot->at)!=loaded||refs(s,loaded)!=before+1){
                if(get<uint64_t>(s,slot->at)==loaded){const uint64_t none=0;api.poke(slot->at,&none,8);}
                else if(refs(s,loaded)==before+1&&api.release)api.release(loaded);
                wait("the streamed entity resource could not be set");continue;}
            stream->set=loaded;
            say(weaponKind(w)+": entity resource (+0x80) set to the streamed "+hex(loaded)+(loaded==stream->held?" (the held object)":" (a new object)")+": "+entityText(s,base,loaded));}
        ++it;}
    const std::string pending=waiting?"waiting for the weapon entity resource stream(s)":"";
    if(add.empty())return pending;
    // Only a weapon parameter that will be complete is registered: with the projectiles registered beside it.
    {auto after=t;for(const auto* w:add)(w->projectile?after.projectiles:after.weapons).push_back({w->id,w->object});
     for(auto it=add.begin();it!=add.end();){
        const auto bad=(*it)->projectile?std::string():weaponIncomplete(s,after,uint8_t((*it)->id));
        if(bad.empty()){++it;continue;}
        say(weaponKind(**it)+" is NOT registered: it would be incomplete here: "+bad);it=add.erase(it);}}
    if(add.empty())return "no held weapon parameter can be registered complete";
    if(!api.registerWeapons)return "the weapon registration native is missing";
    std::vector<uint64_t> objects;for(auto* w:add){objects.push_back(w->object);w->registered=true;}   // cleanup ownership before the native runs
    k.weaponSystem=t.system;
    const size_t weaponsBefore=t.weapons.size(),projectilesBefore=t.projectiles.size();
    api.registerWeapons(objects);
    t=weaponTables(s,base);
    if(!t.read)return "the weapon parameter tables are unreadable after the registration ("+t.why+")";
    std::string failed;
    for(auto* w:add){const auto n=weaponCount(weaponTableOf(t,*w),w->object);
#ifndef MUTANT_WARRIOR_WEAPON_REGISTER_VERIFY
        if(n!=1){if(!n)w->registered=false;failed+=(failed.empty()?"":", ")+weaponKind(*w)+" is in the table "+std::to_string(n)+" times";continue;}
#else
        (void)n;
#endif
        say(weaponKind(*w)+" "+hex(w->object)+" registered with the game's loaded-objects handler (0x29281f0)");}
    say("weapon parameters "+std::to_string(weaponsBefore)+" -> "+std::to_string(t.weapons.size())+", projectile parameters "+std::to_string(projectilesBefore)+" -> "+std::to_string(t.projectiles.size()));
    return failed.empty()?pending:"registration not verified: "+failed;
}
std::string weaponsDrop(const discovery::Sampler& s,mod::ImageBase base,KeptWarrior& k,const WarriorApi& api,const Log& log,const std::string& tag){
    auto say=[&](const std::string& row){log("SPAWN "+tag+": "+row+"\n");};
    std::vector<uint64_t> objects;
    const bool any=std::any_of(k.weapons.begin(),k.weapons.end(),[](const KeptWeapon& w){return w.registered;});
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER_OURS
    if(any)
#else
    if(!k.weapons.empty())
#endif
    {
        auto t=weaponTables(s,base);
        if(!t.read)return "the weapon parameter tables are unreadable ("+t.why+"): the registered parameters and the holds stay";
        if(t.system!=k.weaponSystem&&any){say("the weapon system is another object than at the registration: nothing to unregister");for(auto& w:k.weapons)w.registered=false;}
        else for(auto& w:k.weapons){
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER_OURS
            if(!w.registered)continue;
#endif
            if(weaponCount(weaponTableOf(t,w),w.object))objects.push_back(w.object);else{say(weaponKind(w)+" is no longer in the table: nothing to unregister");w.registered=false;}}
        if(!objects.empty()){
            if(!api.unregisterWeapons)return "the weapon unregistration native is missing: the holds stay";
#ifndef MUTANT_WARRIOR_WEAPON_UNREGISTER
            api.unregisterWeapons(objects);
#endif
            t=weaponTables(s,base);
            if(!t.read)return "the weapon parameter tables are unreadable after the unregistration: the holds stay";
            for(auto& w:k.weapons)if(std::find(objects.begin(),objects.end(),w.object)!=objects.end()){
                if(weaponCount(weaponTableOf(t,w),w.object))return weaponKind(w)+" is still in the table after 0x292b820: the holds stay";
                w.registered=false;say(weaponKind(w)+" "+hex(w.object)+" unregistered with the game's removed-objects handler (0x292b820)");}}
    }
    // The streamed entity resources: out of their parameters, their reference given back, the streams closed.
    for(auto& x:k.weaponStreams){
        if(x.set&&api.poke&&api.release&&get<uint64_t>(s,x.parameter+ParameterEntity)==x.set&&refs(s,x.set)){
            const uint64_t none=0;api.poke(x.parameter+ParameterEntity,&none,8);api.release(x.set);}
#ifndef MUTANT_WARRIOR_WEAPON_STREAM_CLOSE
        if(api.streamClose){api.streamClose(x.ref);say("weapon entity resource stream of "+hex(x.held)+" closed (0x1dda190)");}
#endif
    }
    k.weaponStreams.clear();
    for(auto& l:k.weaponSlots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(l.set){
            const bool ours=api.poke&&api.release&&slot==SlotNow::Kept&&refs(s,l.object);
            if(ours){const uint64_t none=0;api.poke(l.at,&none,8);api.release(l.object);}
            l.set=false;}
        if(l.taken){
            // The reference the slot held came with the pointer: back into the slot, or given back.
            if(api.poke&&slot==SlotNow::Restorable){api.poke(l.at,&l.object,8);say(l.what+" put back");}
            else if(api.release&&heldWarrior(s,base,k,l.object)){api.release(l.object);say(l.what+" could not be put back: its reference given back");}
            l.taken=false;}}
    k.weapons.clear();k.weaponSlots.clear();k.weaponSystem=0;
    return {};
}
void weaponsReport(const discovery::Sampler& s,mod::ImageBase base,const KeptWarrior& k,const std::vector<uint8_t>& ids,const Log& log,const std::string& tag,bool entity){
    auto say=[&](const std::string& row){log("SPAWN "+tag+" "+row+"\n");};
    const auto t=weaponTables(s,base);
    if(!t.read){say("weapon tables unreadable: "+t.why);return;}
    std::string all,usable;
    for(const auto& e:t.weapons){all+=(all.empty()?"":", ")+hex(e.first)+" "+weaponName(uint8_t(e.first));
        if(e.first&&weaponIncomplete(s,t,uint8_t(e.first)).empty()&&(!entity||weaponEntityBad(s,base,t,&k,uint8_t(e.first)).empty()))usable+=(usable.empty()?"":" ")+hex(e.first);}
    say("weapon table: "+std::to_string(t.weapons.size())+" weapon parameters ["+all+"]; "+std::to_string(t.magazines.size())+" magazine, "+std::to_string(t.projectiles.size())+" projectile, "+std::to_string(t.parts.size())+" parts, "+std::to_string(t.attacks.size())+" attack parameters");
    say(std::string("weapon ids with a complete parameter")+(entity?" and a loaded entity resource":"")+" here (usable as weapon=0xNN): ["+usable+"]");
    // Every entry of the table: what a weapon entity would be made from, and the verdict of warriorat's check.
    if(entity)for(const auto& e:t.weapons){if(!e.first)continue;
        const auto incomplete=weaponIncomplete(s,t,uint8_t(e.first)),bad=incomplete.empty()?weaponEntityBad(s,base,t,&k,uint8_t(e.first)):incomplete;
        say("weapon entry "+weaponText(e.first)+" "+hex(e.second)+": entity resource (+0x80) "+entityText(s,base,get<uint64_t>(s,e.second+ParameterEntity))+"; "+(bad.empty()?std::string("usable"):"NOT usable: "+bad));}
    for(const auto id:ids)if(std::none_of(k.weapons.begin(),k.weapons.end(),[&](const KeptWeapon& w){return !w.projectile&&w.id==id;})){
        const auto bad=weaponIncomplete(s,t,id);
        say("weapon id "+weaponText(id)+": no parameter held; in the table: "+(weaponFind(t.weapons,id)?(bad.empty()?std::string("yes, complete"):"yes, INCOMPLETE: "+bad):std::string("MISSING")));}
    for(const auto& w:k.weapons){
        const bool same=heldWarrior(s,base,k,w.object);const uint64_t now=weaponFind(weaponTableOf(t,w),w.id);
        size_t recorded=0,null=0,taken=0;
        for(const auto& l:k.weaponSlots)if(l.owner==w.object){uint64_t at=0;++recorded;if(l.taken)++taken;else if(slotNow(s,base,k,l,at)==SlotNow::Restorable)++null;}
        const auto bad=w.projectile?std::string():weaponIncomplete(s,t,uint8_t(w.id));
        say(weaponKind(w)+" "+hex(w.object)+": "+(same?"same object, references "+std::to_string(refs(s,w.object)):std::string("CHANGED (freed or reused)"))
            +"; in the table: "+(!now?std::string("MISSING (the restore registers the held one)"):now!=w.object?"another object "+hex(now)+" (registered by the game)":w.registered?std::string("registered by the restore"):std::string("registered by the game"))
            +(w.projectile?std::string():"; "+(bad.empty()?std::string("complete"):bad=="names no weapon parameter"?std::string("not checked while missing"):"INCOMPLETE: "+bad))
            +(w.projectile||!same?std::string():"; entity resource (+0x80) "+[&]{
                const uint64_t e=get<uint64_t>(s,w.object+ParameterEntity);std::string o=hex(e);
                const auto stream=std::find_if(k.weaponStreams.begin(),k.weaponStreams.end(),[&](const WeaponStream& x){return x.parameter==w.object;});
                const auto held=std::find_if(k.weaponSlots.begin(),k.weaponSlots.end(),[&](const WarriorSlot& l){return l.entity&&l.at==w.object+ParameterEntity;});
                if(e)o+=std::string(stream!=k.weaponStreams.end()&&stream->set==e?" (the streamed object)":held!=k.weaponSlots.end()&&held->object==e?" (the held object)":" (the game's)")+": "+entityText(s,base,e);
                else if(held!=k.weaponSlots.end())o+=" (held: "+entityText(s,base,held->object)+")";
                if(stream!=k.weaponStreams.end()){const uint64_t l=streamLoaded(s,stream->ref);
                    if(l){const auto bad=streamedBad(s,base,l,stream->held);o+=", stream loaded "+hex(l)+(l==stream->held?" (the held object)":" (a new object)")+": "+entityText(s,base,l)+(bad.empty()?std::string(", usable"):", NOT usable: "+bad);}
                    else o+=", stream requested, not loaded";}
                else o+=", no stream";
                if(entity&&w.id){const auto bad=weaponEntityBad(s,base,t,&k,uint8_t(w.id));o+=bad.empty()?std::string("; weapon entity can be made"):bad=="names no weapon parameter"?std::string():"; NO weapon entity: "+bad;}
                return o;}())
            +"; references recorded "+std::to_string(recorded)+", null "+std::to_string(null)+", taken out "+std::to_string(taken));}
}
namespace detail {
const char* streamText(int stream){return stream==2?"loaded":stream==1?"linked, not loaded":"no link";}
}
void warriorKeep(const discovery::Sampler& s,mod::ImageBase base,const Command& c,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorkeep refused: "+why+"; nothing is held, do not rely on it after the replay\n");};
    if(c.verb!=Verb::WarriorKeep||!api.addRef||!api.release)return refuse("not a keep or the reference natives are missing");
    if(state.kept){
        const auto why=warriorIntact(s,base,*state.kept);
        log("SPAWN warriorkeep: resource "+hex(state.kept->resource)+" is kept already ("+(why.empty()?std::string("intact"):why)+"); warriordrop first for another\n");return;}
    try{
        uint64_t resource=c.address;
        if(!resource){for(const auto& u:readUnits(s,base)){
            if(u.vtable!=game::DSMuleGameActorUnit::Vtable||reflectedType(s,base,u.resource)!=MuleResourceType||get<uint8_t>(s,u.resource+0x58,0xff)!=4)continue;
            if(resource)throw std::runtime_error("multiple battle warrior resources; give a humaninv resource address");
            resource=u.resource;}}
        // The same strict read warriorat makes: exact classes, type 4, config, unit config, variation, loaded body
        // data with its entity resource, a readable pool.
        const auto pool=warriorPool(s,base,resource);
        KeptWarrior k;k.resource=resource;k.resourceVtable=rvaOf(s,base,resource);k.uuid=pool.unit.uuid;
        uint64_t unitConfig=0,lowLod=0,body=bodyData(s,resource),entity=0,second=0;
        if(!s.read(resource+MuleUnitConfig,&unitConfig,8)||!unitConfig||!s.read(resource+MuleLowLod,&lowLod,8)
           ||!body||!s.read(body+BodyEntityResource,&entity,8)||!entity||!s.read(body+BodySecondResource,&second,8))
            throw std::runtime_error("unit config, low-LOD data or body data unreadable");
        // What is held, and the slot that names it (owner 0: no slot). Nested: one level down in a held object; such
        // an object that is not a counted engine object is left out, never a refusal.
        struct Want{uint64_t object;std::string what;bool required;uint64_t owner,at;bool nested;uint64_t array,arrayData;uint32_t arrayCount;};
        std::vector<Want> wants={{resource,"unit resource",true,0,0,false,0,0,0},
            {pool.config,"config (+0x60)",true,resource,resource+MuleConfig,false,0,0,0},{unitConfig,"unit config (+0x68)",true,resource,resource+MuleUnitConfig,false,0,0,0},
            {lowLod,"low-LOD data (+0x70)",true,resource,resource+MuleLowLod,false,0,0,0},{pool.variation,"variation (+0x80)",false,resource,resource+MuleVariation,false,0,0,0},
            {body,"body data",true,0,0,false,0,0,0},
            {entity,"body entity resource (+0x38)",true,body,body+BodyEntityResource,false,0,0,0},{second,"body second resource (+0x40)",false,body,body+BodySecondResource,false,0,0,0}};
        auto nest=[&](uint64_t owner,uint64_t offset,const std::string& what){wants.push_back({get<uint64_t>(s,owner+offset),what,false,owner,owner+offset,true,0,0,0});};
        nest(lowLod,0x20,"low-LOD data's annihilation effect (+0x20)");nest(lowLod,0x28,"low-LOD data's necrosis effect (+0x28)");
        nest(entity,0x48,"entity resource's activation policy (+0x48)");nest(entity,0x58,"entity resource's model (+0x58)");nest(entity,0x68,"entity resource's default faction (+0x68)");
        if(rvaOf(s,base,entity)==ControlledEntityVtable){
            nest(entity,0x138,"entity resource's aim resource (+0x138)");nest(entity,0x140,"entity resource's impact effect (+0x140)");nest(entity,0x148,"entity resource's updater (+0x148)");}
        else log("SPAWN warriorkeep: the body entity resource is not a DSControlledEntityResource (vtable "+hex(rvaOf(s,base,entity))+"): its +0x138..+0x148 are not held\n");
        {uint32_t count=0;uint64_t data=0;
            if(s.read(entity+EntityComponents,&count,4)&&s.read(entity+EntityComponents+8,&data,8)&&count&&count<=MaxComponents&&data)
                for(uint32_t c=0;c<count;++c)wants.push_back({get<uint64_t>(s,data+8*uint64_t(c)),"entity resource's component "+std::to_string(c),false,entity,data+8*uint64_t(c),true,EntityComponents,data,count});
            else if(count)log("SPAWN warriorkeep: the entity resource's "+std::to_string(count)+" component resource(s) are not held (over "+std::to_string(MaxComponents)+", or unreadable)\n");}
        // Everything is checked before the first reference is taken.
        auto counted=[&](uint64_t o){return imageObject(s,base,o)&&refs(s,o);};
#ifndef MUTANT_WARRIOR_KEEP_MISSING
        for(const auto& w:wants){
            if(w.nested)continue;
            if(!w.object){if(w.required)throw std::runtime_error(w.what+" is null");continue;}
            if(!counted(w.object))throw std::runtime_error(w.what+" "+hex(w.object)+" has no image vtable or no references");}
#endif
        bool failed=false;
        for(const auto& w:wants){
            if(!w.object){log("SPAWN warriorkeep: "+w.what+" is null: not held (the game allows it)\n");continue;}
#ifndef MUTANT_WARRIOR_KEEP_NESTED
            if(w.nested&&!counted(w.object)){log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" has no image vtable or no references: not held\n");continue;}
#endif
            if(std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==w.object;}))log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" is held already (shared)\n");
            else{
                const uint32_t before=refs(s,w.object);
#ifndef MUTANT_WARRIOR_KEEP_REF
                api.addRef(w.object);
#endif
                const uint32_t after=refs(s,w.object);
                if(after!=before+1){log("SPAWN warriorkeep: "+w.what+" reference increment not verified ("+std::to_string(before)+" -> "+std::to_string(after)+")\n");failed=true;break;}
                k.held.push_back({w.object,rvaOf(s,base,w.object),w.what});
                log("SPAWN warriorkeep: "+w.what+" "+hex(w.object)+" vtable "+hex(k.held.back().vtable)+", references "+std::to_string(before)+" -> "+std::to_string(after)+"\n");}
            // The slot that names it, as it is now: an unload clears it, warriorrestore sets it again.
            if(w.owner){WarriorSlot l;l.owner=w.owner;l.at=w.at;l.object=w.object;l.what=w.what;l.array=w.array;l.arrayData=w.arrayData;l.arrayCount=w.arrayCount;k.slots.push_back(l);}}
        if(failed){
            for(auto it=k.held.rbegin();it!=k.held.rend();++it)if(rvaOf(s,base,it->object)==it->vtable&&refs(s,it->object))api.release(it->object);
            return refuse("hold incomplete (the new references were given back)");}
        k.body=body;
        // The config's weapon ids as they read while the replay's files are loaded: a new body needs a weapon
        // parameter for each (0x2ac07c0), and warriorat compares the config with this record in the world.
        k.config=pool.config;
        if(const auto ids=byteArray(s,pool.config+ConfigWeaponIds)){k.weaponIds=*ids;k.weaponIdsRead=true;}
        {const auto needs=warriorNeeds(s,base,pool.config,nullptr);
         log("SPAWN warriorkeep: "+warriorNeedsText(pool.config,nullptr,needs)+(k.weaponIdsRead?"; recorded":"; NOT recorded")+"\n");}
        // The weapon parameters of those ids (and of id 0, asked for in the slots past the list) come and go with
        // the replay's file: held here with what they reference, registered again by warriorrestore.
        {auto ids=k.weaponIds;ids.push_back(0);weaponsKeep(s,base,k,ids,api,log,"warriorkeep");}
        if(c.weapon>=0){k.fallback=c.weapon;
            const auto bad=weaponsMissing(s,base,{uint8_t(c.weapon)});
            log("SPAWN warriorkeep: fallback weapon "+weaponText(uint16_t(c.weapon&0xff))+" recorded (used by warriorat when the unit's own weapon has no complete parameter); here: "+(bad.empty()?std::string("complete"):bad)+"\n");}
        state.kept=k;
        log("SPAWN warriorkeep ready: resource "+hex(resource)+" UUID "+fullUuid(s,resource+game::BtUnitResource::Original)+", "+std::to_string(k.held.size())+" objects held, "+std::to_string(k.slots.size())+" references recorded; the replay may end (warriorrelease first)\n");
    }catch(const std::exception& e){refuse(e.what());}
}
void warriorKeptRead(const discovery::Sampler& s,mod::ImageBase base,const WarriorState& state,const Log& log){
    if(!state.kept){log("SPAWN warriorkept: nothing kept\n");return;}
    const auto& k=*state.kept;const auto why=warriorIntact(s,base,k);
    WarriorUnits u;const bool read=warriorUnits(s,base,k.resource,k.uuid,u);
    // The stream is read whenever the resource is still the kept object (its references may be cleared).
    const bool same=warriorSame(s,base,k).empty();
    const int stream=same?bodyStream(s,k.resource):0;const uint64_t body=same?bodyData(s,k.resource):0;
    const bool heldBody=std::any_of(k.held.begin(),k.held.end(),[&](const ArenaHold& h){return h.object==body;});
    const bool relink=same&&!stream&&heldWarrior(s,base,k,k.body);
    log("SPAWN warriorkept: resource "+hex(k.resource)+" "+(why.empty()?std::string("intact"):why)+", references "+std::to_string(refs(s,k.resource))
        +", unit "+(!read?std::string("unreadable"):u.unit?hex(u.unit)+" pool "+std::to_string(u.pool)+" live "+std::to_string(u.live):std::string("not loaded"))
        +", units with its UUID "+(read?std::to_string(u.sameUuid):std::string("unknown"))+(k.listed?", listed by warriorrestore":"")
        +", body stream "+(stream==2?"loaded "+hex(body)+(heldBody?" (the held object)":" (a new object)"):stream==1?std::string("linked, not loaded"):!same?std::string("not read"):relink?std::string("no link (warriorrestore links it again from the held body data)"):std::string("no link"))
        +", owned warriors "+std::to_string(state.owned.size())+"\n");
    for(const auto& h:k.held){
        const bool object=rvaOf(s,base,h.object)==h.vtable;
        log("SPAWN warrior held "+h.what+" "+hex(h.object)+": "+(object?"same object, references "+std::to_string(refs(s,h.object)):std::string("vtable changed (freed or reused)"))+"\n");}
    if(!same)return;
    for(const auto& l:k.slots){
        const auto text=slotText(s,base,k,l);
        log("SPAWN warrior reference "+(text.empty()?l.what+" names "+hex(l.object)+" as kept":text)+(l.set?" (set by warriorrestore)":"")+"\n");}
    {auto ids=k.weaponIds;ids.push_back(0);if(k.fallback>=0)ids.push_back(uint8_t(k.fallback));weaponsReport(s,base,k,ids,log,"warrior",true);}
    // The body the game would use: the stream's loaded data and the entity resource it names (a held one had its own
    // references cleared by the unload; only one level of them is held and set again).
    const uint64_t entity=body?get<uint64_t>(s,body+BodyEntityResource):0;
    if(body){
        log("SPAWN warrior loaded body data "+hex(body)+": entity resource (+0x38) "+hex(entity)+(entity&&heldWarrior(s,base,k,entity)?" (the held object: deeper references than those listed are not held)":entity?" (a new object)":" (NULL: no body can be made)")
            +", second resource (+0x40) "+pointerField(s,body+BodySecondResource)+"\n");}
    // What a body's realization needs and what of it is missing now: warriorat refuses on the same reads.
    const auto needs=warriorNeeds(s,base,k.config,&k);
    std::vector<std::string> missing;
    if(!why.empty())missing.push_back("the kept resource is "+why);
    if(!read||!u.unit)missing.push_back("no unit (warriorrestore makes it)");
    if(stream!=2)missing.push_back("the body stream is not loaded");
    else if(!entity)missing.push_back("the loaded body data names no entity resource");
    missing.insert(missing.end(),needs.missing.begin(),needs.missing.end());
    log("SPAWN warrior realization needs: a unit, a loaded body stream with an entity resource, config, unit config and low-LOD data, a weapon parameter for each weapon id of a new actor (0x2ac07c0), a pending record per actor\n");
    log("SPAWN warrior realization: "+warriorNeedsText(k.config,&k,needs)+"\n");
    std::string all;for(size_t i=0;i<missing.size();++i)all+=(i?"; ":"")+missing[i];
    log("SPAWN warrior realization "+(missing.empty()?std::string("ready: warriorat would not be refused for any of these"):"NOT ready: "+all)+"\n");
}
void warriorRestore(const discovery::Sampler& s,mod::ImageBase base,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriorrestore refused: "+why+"\n");};
    if(!state.kept)return refuse("nothing kept (warriorkeep inside the Cliff replay first)");
    if(!api.list||!api.poke||!api.addRef)return refuse("the listing or reference natives are missing");
#ifndef MUTANT_WARRIOR_STREAMED
    if(state.kept->streamed)return refuse("the warrior unit was streamed by humanload: nothing to restore (humanunload gives it back)");
#endif
    auto& k=*state.kept;
#ifndef MUTANT_WARRIOR_RESTORE_INTACT
    if(const auto why=warriorSame(s,base,k);!why.empty())return refuse(why);
#endif
    // Every refusal comes before the first write. A reference the unload cleared is set again below; one that names
    // another object, or whose object is no longer held, is never written.
    for(const auto& l:k.slots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(slot==SlotNow::Kept||slot==SlotNow::Restorable||slot==SlotNow::Gone)continue;
#ifdef MUTANT_WARRIOR_RESTORE_OTHER
        if(slot==SlotNow::Other)continue;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_UNHELD
        if(slot==SlotNow::Unheld)continue;
#endif
        return refuse((l.owner==k.resource?"the unit resource's ":"")+slotText(s,base,k,l)+": nothing written");}
#ifndef MUTANT_WARRIOR_RESTORE_HANDLE
    // The unit's start (0x22f70c0) reads the body stream's handle with no test.
    if(!get<uint64_t>(s,k.resource+BodyStream))return refuse("the body stream's handle (resource+0x38) is null or unreadable: the unit's start reads it untested");
#endif
    uint64_t manager=0;WarriorUnits u;
    if(!s.read(base+game::GameActorManager::Slot,&manager,8)||!manager||!warriorUnits(s,base,k.resource,k.uuid,u))return refuse("the current world's actor manager or unit list is unreadable");
#ifndef MUTANT_WARRIOR_RESTORE_UUID
    // The request finds its unit by UUID: a second unit with it (the replay loaded again) would be ambiguous.
    if(!u.unit&&u.sameUuid)return refuse("another loaded unit resource carries the kept UUID (the replay runs?); warriordrop, then keep that one");
#endif
    // The references first: the actor setup reads config and unit config, and the necrosis effect the low-LOD data,
    // with no test. Each slot is an engine reference: it gets a reference of its own, which warriordrop gives back.
    for(auto& l:k.slots){uint64_t now=0;const auto slot=slotNow(s,base,k,l,now);
        if(slot==SlotNow::Gone){log("SPAWN warriorrestore: "+slotText(s,base,k,l)+"\n");continue;}
        bool write=slot==SlotNow::Restorable;
#ifdef MUTANT_WARRIOR_RESTORE_OTHER
        write=write||slot==SlotNow::Other;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_UNHELD
        write=write||slot==SlotNow::Unheld;
#endif
#ifdef MUTANT_WARRIOR_RESTORE_NESTED
        write=write&&l.owner==k.resource;
#endif
        if(!write)continue;
        const uint32_t before=refs(s,l.object);
#ifndef MUTANT_WARRIOR_RESTORE_SLOTS
        api.poke(l.at,&l.object,8);
#endif
#ifndef MUTANT_WARRIOR_RESTORE_SLOT_REF
        api.addRef(l.object);
#endif
        const bool written=get<uint64_t>(s,l.at)==l.object,counted=refs(s,l.object)==before+1;
        if(!written||!counted){
            // Never leave a slot naming an object without its reference, or a reference without its slot.
            if(written&&!counted){const uint64_t none=0;api.poke(l.at,&none,8);}
            if(!written&&counted&&api.release)api.release(l.object);
            return refuse(l.what+" could not be set to the held "+hex(l.object)+" (write or reference not verified): no unit made");}
        l.set=true;
        log("SPAWN warriorrestore: "+l.what+" was null after the replay's unload: set to the held "+hex(l.object)+", references "+std::to_string(before)+" -> "+std::to_string(refs(s,l.object))+"\n");}
    // The body link: a stream without a link never loads (the request is a no-op) and the unit would make no body.
    // The streaming manager links a reference to a target object from that object's Location and UUID.
    int stream=bodyStream(s,k.resource);
#ifndef MUTANT_WARRIOR_RESTORE_LINK_ANY
    if(!stream)
#endif
    {
        const bool held=heldWarrior(s,base,k,k.body);
#ifndef MUTANT_WARRIOR_RESTORE_LINK
        if(held&&api.link){api.link(k.resource+BodyStream,k.body);stream=bodyStream(s,k.resource);
            log("SPAWN warriorrestore: the body stream had no link after the replay's unload: linked again from the held body data "+hex(k.body)+", now "+(stream?streamText(stream):"STILL NO LINK")+"\n");}
        else
#endif
            log(std::string("SPAWN warriorrestore: the body stream has no link and ")+(held?"the link native is missing":"the body data is no longer held")+": a unit made now gets no body\n");
    }
    // The weapon parameters before the unit: no actor can be made while one is missing (warriorat's guard).
    // A soldier's weapon needs its entity: the parameter is registered once its entity resource has streamed again.
    if(const auto why=weaponsRestore(s,base,k,api,WeaponEntity::Stream,log,"warriorrestore");!why.empty())
        log("SPAWN warriorrestore: weapons: "+why+"; until then warriorat arms a warrior with a world weapon (weapon=0xNN, the keep's, or the first usable of 0x3b 0x4f 0x3f) or refuses\n");
    if(u.unit){log("SPAWN warriorrestore: the unit "+hex(u.unit)+" of the kept resource is loaded already (the replay's, or restored before): nothing to do\n");return;}
#ifndef MUTANT_WARRIOR_RESTORE_RECEIPT
    k.listed=true;k.manager=manager;   // cleanup ownership before the native runs
#endif
    api.list(k.resource);
    k.listed=true;k.manager=manager;
    WarriorUnits after;
    if(!warriorUnits(s,base,k.resource,k.uuid,after)||!after.unit||rvaOf(s,base,after.unit)!=game::DSMuleGameActorUnit::Vtable){
        if(warriorUnits(s,base,k.resource,k.uuid,after)&&!after.unit)k.listed=false;
        return refuse("the handler made no MULE unit for the kept resource (MaxInstanceCount over the id range, or the list is unreadable)");}
    stream=bodyStream(s,k.resource);
    log("SPAWN warriorrestore: unit "+hex(after.unit)+" made from the kept resource "+hex(k.resource)+", pool "+std::to_string(after.pool)+" live "+std::to_string(after.live)
        +", body stream "+(stream==2?"loaded "+hex(bodyData(s,k.resource)):stream==1?std::string("linked, not loaded yet (it streams: warriorkept until loaded)"):std::string("NO LINK: the body cannot stream here"))+"\n");
}
void warriorDrop(const discovery::Sampler& s,mod::ImageBase base,WarriorState& state,const WarriorApi& api,const Log& log){
    auto refuse=[&](const std::string& why){log("SPAWN warriordrop refused: "+why+"\n");};
    if(!state.kept){log("SPAWN warriordrop: nothing kept\n");return;}
    if(!api.release||!api.unlist)return refuse("the release natives are missing");
#ifndef MUTANT_WARRIOR_STREAMED
    if(state.kept->streamed)return refuse("the warrior unit was streamed by humanload: humanunload gives it back");
#endif
    auto& k=*state.kept;
#ifndef MUTANT_WARRIOR_DROP_OWNED
    if(!state.owned.empty())return refuse(std::to_string(state.owned.size())+" owned warrior(s) still live on this resource: warriorrelease first");
#endif
    if(k.listed){
        uint64_t manager=0;WarriorUnits u;const auto why=warriorSame(s,base,k);
        if(!s.read(base+game::GameActorManager::Slot,&manager,8)||!warriorUnits(s,base,k.resource,k.uuid,u))return refuse("the actor manager or unit list is unreadable: the restored unit stays, nothing given back");
        if(manager!=k.manager||!u.unit){log("SPAWN warriordrop: the unit warriorrestore made is gone (another actor manager or unit list): nothing to unlist\n");k.listed=false;}
        else{
            // The unit reads the resource every frame: it goes before the references, and only as the kept object.
            if(!why.empty())return refuse("the restored unit is listed but the kept resource changed ("+why+"): left alone");
#ifndef MUTANT_WARRIOR_DROP_LIVE
            if(u.live)return refuse("the restored unit has "+std::to_string(u.live)+" live actor(s): warriorrelease first");
#endif
#ifndef MUTANT_WARRIOR_DROP_UNLIST
            api.unlist(k.resource);
#endif
            WarriorUnits after;
            if(!warriorUnits(s,base,k.resource,k.uuid,after)||after.unit)return refuse("the unit is still listed after 0x22fb000: the references stay");
            k.listed=false;log("SPAWN warriordrop: restored unit "+hex(u.unit)+" taken away (0x22fb000)\n");}
    }
    // The weapon parameters registered here leave the table before anything they name is given back.
    if(const auto why=weaponsDrop(s,base,k,api,log,"warriordrop");!why.empty())return refuse(why);
    // The references warriorrestore set: null again and their reference given back, while the slot's owner is still
    // the object it was and the slot still names what was set (a freed owner released them itself).
    for(auto& l:k.slots)if(l.set){
        uint64_t now=0;const bool ours=api.poke&&slotNow(s,base,k,l,now)==SlotNow::Kept&&refs(s,l.object);
#ifndef MUTANT_WARRIOR_DROP_SLOTS
        if(ours){const uint64_t none=0;api.poke(l.at,&none,8);api.release(l.object);}
#endif
        log("SPAWN warriordrop: "+l.what+(ours?" null again, its reference on "+hex(l.object)+" given back":std::string(" changed: left alone"))+"\n");
        l.set=false;}
    for(auto it=k.held.rbegin();it!=k.held.rend();++it){
#ifndef MUTANT_WARRIOR_DROP_CHANGED
        if(rvaOf(s,base,it->object)!=it->vtable||!refs(s,it->object)){log("SPAWN warriordrop: "+it->what+" "+hex(it->object)+" changed: left alone\n");continue;}
#endif
        api.release(it->object);log("SPAWN warriordrop: "+it->what+" "+hex(it->object)+" given back\n");}
    state.kept.reset();
}
void warriorBody(const discovery::Sampler& s,mod::ImageBase base,const MuleApi& api,const WarriorApi& wapi,WarriorState& state,const Log& log){
    if(state.owned.empty()){log("WARRIORBODY: no owned warriors\n");return;}
    auto line=[&](uint64_t actor){
        const uint64_t weak=get<uint64_t>(s,actor+game::GameActor::EntityWeak);
        return "LOD "+field<uint32_t>(s,actor+game::GameActor::Lod)+" weak body "+hex(weak)+" body class "+hex(rvaOf(s,base,weak>=game::WeakPtrRTTITarget::Bias?weak-game::WeakPtrRTTITarget::Bias:0))+" flags "+hex(get<uint32_t>(s,actor+ActorFlags))+" state "+field<uint32_t>(s,actor+0xea0);};
    for(const auto& o:state.owned){
        try{
            const auto pool=warriorPool(s,base,o.resource);const auto member=std::find(pool.ids.begin(),pool.ids.end(),o.id);
#ifndef MUTANT_WARRIOR_BODY_OWNED
            if(pool.unit.address!=o.unit||member==pool.ids.end()||pool.actors[size_t(member-pool.ids.begin())]!=o.actor||!api.findActor||api.findActor(o.id)!=o.actor
               ||get<uint8_t>(s,o.actor+game::GameActor::Live)!=1)throw std::runtime_error("owned actor identity changed or not live");
#else
            (void)member;
#endif
            const int stream=bodyStream(s,o.resource);uint32_t lod=0xff,flags=0;uint64_t weak=0;uint8_t noLod=1;
            if(!s.read(o.actor+game::GameActor::Lod,&lod,4)||!s.read(o.actor+game::GameActor::EntityWeak,&weak,8)||!s.read(o.actor+ActorFlags,&flags,4)||!s.read(o.actor+ActorNoLod,&noLod,1))throw std::runtime_error("actor LOD/body unreadable");
            log("WARRIORBODY id "+hex(o.id)+" actor "+hex(o.actor)+" before: "+line(o.actor)+" stream "+(stream==2?"loaded":stream==1?"linked, not loaded":"no link")+"\n");
            // What the body's realization reads untested: printed, and an actor that lacks it is never promoted and
            // is held without a LOD so that the unit's update makes no body for it either.
            const KeptWarrior* kept=state.kept&&o.resource==state.kept->resource?&*state.kept:nullptr;
            auto needs=warriorNeeds(s,base,pool.config,kept);needs.set=false;   // read only here: warriorat set the list
            log("WARRIORBODY id "+hex(o.id)+" realization: "+warriorNeedsText(pool.config,kept,needs)+", actor's own "+idsText(byteArray(s,o.actor+ActorWeaponIds).value_or(std::vector<uint8_t>{}))+"\n");
#ifndef MUTANT_WARRIOR_BODY_ONCE
            if(weak||lod!=0){log("WARRIORBODY id "+hex(o.id)+(weak&&lod==2?" realized by the game: nothing to do\n":" not at LOD 0 without a body: left to the game\n"));continue;}
#endif
            // Before the stream test: an actor waiting for its stream would get its body when the stream loads.
#ifndef MUTANT_WARRIOR_WEAPON_BODY
            if(!needs.tableRead)throw std::runtime_error("the weapon parameters are unreadable: no promotion");
            if(const auto bad=actorWeapons(s,o.actor,needs,nullptr);!bad.empty()){
                const bool held=holdUnrealized(s,o.actor,api.poke);
                throw std::runtime_error(bad+": no promotion, the body's weapon component would fault (0x293a5c1); "+(held?"held without a LOD (actor+0x1086 = 1)":"NOT held without a LOD")+": warriorrelease now");}
#endif
#ifndef MUTANT_WARRIOR_BODY_STREAM
            // The game's LOD pass skips these itself (0x2ae2040 without a loaded stream; 0x2ad13b0 for flag bits 0
            // and 12 and the byte +0x1086): promoting one would go against it.
            if(stream!=2)throw std::runtime_error("the body stream is not loaded: no promotion (the game's unit update makes none either)");
            if((flags&0x1001)||noLod)throw std::runtime_error("the game keeps this actor without a LOD (flags bit 0/12 or +0x1086): no promotion");
            if(const auto bad=badActor(s,pool,o.actor);!bad.empty())throw std::runtime_error(bad+": no promotion");
#endif
            if(!wapi.promote)throw std::runtime_error("the promotion native is missing");
            wapi.promote(o.actor);
            const uint64_t now=get<uint64_t>(s,o.actor+game::GameActor::EntityWeak);
            log("WARRIORBODY id "+hex(o.id)+" after 0x22f6e90: "+line(o.actor)+(now&&get<uint32_t>(s,o.actor+game::GameActor::Lod)==2?"; promoted":"; NOT realized (the body creation returned nothing: entity pool or resource)")+"\n");
        }catch(const std::exception& e){log("WARRIORBODY refused id "+hex(o.id)+": "+e.what()+"\n");}
    }
}
void higgsInventory(const discovery::Sampler& s,mod::ImageBase b,const MuleApi& api,const MissionApi& missions,const Log& log){
    humanInventory(s,b,api,missions,log);
    for(const auto& u:readUnits(s,b))if(u.vtable==HiggsUnitVtable){
        const auto actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<u.pool;++i){const auto actor=get<uint64_t>(s,actors+8*i),config=get<uint64_t>(s,actor+0x180),locator=get<uint64_t>(s,actor+game::GameActor::Locator);
            log("HIGGSINV actor "+hex(actor)+" locator "+hex(locator)+" locatorConfig "+pointerField(s,locator+0xb0)+" config "+hex(config)+" type "+hex(reflectedType(s,b,config))
                +" P1/P2/P3 "+field<float>(s,config+0x40)+","+field<float>(s,config+0x44)+","+field<float>(s,config+0x48)+"\n");
            for(auto offset:{0x20u,0x30u,0x50u,0x78u,0x88u})log("HIGGSINV config array "+hex(offset)+" count "+field<int32_t>(s,config+offset)+" data "+pointerField(s,config+offset+8)+"\n");
            const auto n=get<uint32_t>(s,actor+0x130);const auto data=get<uint64_t>(s,actor+0x138);
            for(uint32_t j=0;j<std::min(n,uint32_t(MaxComponents));++j){Vec3 v{};log("HIGGSINV candidate "+std::to_string(j)+" "+(s.read(data+24*j,v.data(),24)?text(v):"unknown")+"\n");}
        }}
}
void humanInventory(const discovery::Sampler& s,mod::ImageBase base,const MuleApi& api,const MissionApi& missions,const Log& log,const std::vector<WarriorOwned>* owned){
    // Deliberately independent of storyboss::readLocal: no BossBattle/replay early-return, no sharing or writes.
    const auto units=readUnits(s,base);size_t found=0;
    for(const auto& u:units){
        const auto type=reflectedType(s,base,u.resource);const auto muleType=get<uint8_t>(s,u.resource+0x58,0xff);
        if(u.vtable!=HiggsUnitVtable&&u.vtable!=CliffUnitVtable&&!(u.vtable==game::DSMuleGameActorUnit::Vtable&&(muleType==3||muleType==4)))continue;
        ++found;
        log("HUMANINV resource "+hex(u.resource)+" type "+hex(type)+" UUID "+fullUuid(s,u.resource+game::BtUnitResource::Original)+" unit "+hex(u.address)+" unitClass "+hex(u.vtable)+" MuleType "+(u.vtable==game::DSMuleGameActorUnit::Vtable?std::to_string(muleType):"n/a")+" pool "+std::to_string(u.pool)+" live "+std::to_string(u.live)+" bodyHandle "+pointerField(s,u.resource+0x38)+" streamFlags "+pointerField(s,get<uint64_t>(s,u.resource+0x38)+8)+" bodyData "+hex(bodyData(s,u.resource))+" bodyDataClass "+hex(rvaOf(s,base,bodyData(s,u.resource)))+" config "+(u.vtable==game::DSMuleGameActorUnit::Vtable?pointerField(s,u.resource+0x60):"n/a")+" variation "+(u.vtable==game::DSMuleGameActorUnit::Vtable?pointerField(s,u.resource+0x80):"n/a")+" scene/nav unknown\n");
        const auto actors=get<uint64_t>(s,u.address+game::GameActorUnit::Actors);
        for(uint32_t i=0;i<u.pool;++i){const auto a=get<uint64_t>(s,actors+8*i);if(!a)continue;
            const auto id=get<uint32_t>(s,a+8,game::GameActor::NoActor);const auto live=field<uint8_t>(s,a+game::GameActor::Live);
            std::string lookup="unknown";
#ifndef MUTANT_WARRIOR_INVENTORY_LOOKUP
            if(api.findActor)lookup=hex(api.findActor(id));
#else
            lookup=hex(actorOf(s,base,id));
#endif
            log("HUMANINV actor "+hex(a)+" class "+hex(rvaOf(s,base,a))+" id "+hex(id)+" kind "+std::to_string((id>>13)&0xff)+" poolSlot "+std::to_string(i)+" live "+live+" nativeLookup "+lookup+" matchesPool "+(lookup==hex(a)?"yes":"no/unknown")+" LOD "+field<uint32_t>(s,a+0x24)+" locator "+pointerField(s,a+0x18)+" weakBody "+pointerField(s,a+0x68)+" bodyClass "+hex(rvaOf(s,base,get<uint64_t>(s,a+0x68)>=0x20?get<uint64_t>(s,a+0x68)-0x20:0))+" components/weapon/target/AI unknown\n");
            if(u.vtable==HiggsUnitVtable)log("HUMANINV higgs "+hex(a)+" config "+pointerField(s,a+0x180)+" phase "+field<uint8_t>(s,a+0x154)+" life "+field<float>(s,a+0x158)+" pending "+field<int32_t>(s,a+0x188)+" fullLives "+field<float>(s,a+0x160)+","+field<float>(s,a+0x164)+","+field<float>(s,a+0x168)+" candidates "+field<int32_t>(s,a+0x130)+" marks "+field<int32_t>(s,a+0x140)+"\n");
            if(u.vtable==game::DSMuleGameActorUnit::Vtable)log("HUMANINV warrior "+hex(a)+" state "+field<uint32_t>(s,a+0xea0)+" flags "+field<uint32_t>(s,a+0xea4)+" reinforcementIndex "+std::to_string(listed(s,base,id))+" campMapSlot "+std::to_string(mapSlot(s,base+ReinforceCamps,CampEntry,id))+" routeMapSlot "+std::to_string(mapSlot(s,base+ReinforceRoutes,RouteEntry,id))+" (-1 means absent or unreadable)\n");
            // Actor fields the setup 0x2aae2d0 and the request 0x2b2dce0 write, and those the LOD pass 0x2ad13b0 reads.
            if(u.vtable==game::DSMuleGameActorUnit::Vtable&&get<uint8_t>(s,a+game::GameActor::Live))log("HUMANINV warrior "+hex(a)+" ai state11c "+field<uint32_t>(s,a+0x11c)+" flags120 "+pointerField(s,a+0x120)+" config "+pointerField(s,a+ActorConfig)+" unitConfig "+pointerField(s,a+ActorUnitConfig)+" variation "+pointerField(s,a+ActorVariation)+" stream "+pointerField(s,a+ActorStream)
                +" campEntry "+pointerField(s,a+0x350)+" campActor "+field<uint32_t>(s,a+0x374)+" timer "+field<float>(s,a+0x39c)+" lifetime "+field<float>(s,a+0x3a0)+" lodRank "+field<int32_t>(s,a+0x36c)+" noLod "+field<uint8_t>(s,a+ActorNoLod)+" pending "+pointerField(s,a+ActorPending)
                +" owned "+(owned&&std::any_of(owned->begin(),owned->end(),[&](const WarriorOwned& o){return o.actor==a&&o.id==id;})?"yes":"no")+"; target/weapon: no actor offset established (the entity's AI holds them)\n");
            if(u.vtable==CliffUnitVtable)log("HUMANINV cliff "+hex(a)+" locator "+pointerField(s,a+0xb0)+" config "+pointerField(s,a+0xb8)+" battlePoint "+pointerField(s,a+0x170)+" nextPoint "+pointerField(s,a+0x178)+" camp "+pointerField(s,a+0xd8)+" life "+field<float>(s,a+0x160)+" escapes "+field<int32_t>(s,a+0x210)+"\n");
        }
    }
    log("HUMANINV registered human/warrior resources "+std::to_string(found)+"; unregistered resources unknown (no heap scan)\n");
    const auto flags=get<uint64_t>(s,base+game::DSGameState::Slot);
    log("HUMANINV gameFlags "+pointerField(s,flags+8)+" initialHiggsPhase "+field<int8_t>(s,base+0x7bff310)+" replayFact12 "+(missions.replayRuns?std::to_string(missions.replayRuns()):"unknown")+"\n");
    for(uint32_t id:{20615u,25320u}){Command c;c.verb=Verb::MissionCheck;c.address=id;
        if(missions.lookup&&missions.canStart&&missions.busy)missionCheck(s,base,c,missions,log);
        else log("HUMANINV mission "+std::to_string(id)+" gates unknown\n");}
    if(api.objects&&tableType(s,base,base+MissionSceneVtable)){const auto scenes=api.objects(tableType(s,base,base+MissionSceneVtable));
        log("HUMANINV registry mission scenes "+std::to_string(scenes.size())+"; completeness/arena match unknown\n");
        for(const auto scene:scenes){if(rvaOf(s,base,scene)!=MissionSceneVtable){log("HUMANINV scene "+hex(scene)+" class mismatch\n");continue;}
            log("HUMANINV scene "+hex(scene)+" UUID "+fullUuid(s,scene+MissionScene)+" activation "+pointerField(s,scene+ActivationFact)+" unloading "+pointerField(s,scene+UnloadingFact)+" fact values unknown (scenefact ADDRESS 2)\n");}}
    else log("HUMANINV scene registry unavailable\n");
}
// ---- Higgs: the lab's keep, kept, restore and drop (higgsRun hands them here) ----
bool detail::higgsLabVerb(Verb v){return v==Verb::HiggsKept||v==Verb::HiggsKeep||v==Verb::HiggsDrop||v==Verb::HiggsRestore;}
void detail::higgsLab(const discovery::Sampler& s,mod::ImageBase b,const Command& c,HiggsState& state,const HiggsApi& api,const Log& log,const char* name){
    auto say=[&](const std::string& row){log("SPAWN "+std::string(name)+": "+row+"\n");};
    auto& rapi=api.resources;
    if(c.verb==Verb::HiggsKept){
        if(!state.kept){say("nothing kept");return;}
        const auto& h=*state.kept;const auto& k=h.refs;
        try{higgsSame(s,b,h,true);say("intact");}catch(const std::exception& e){say(e.what());}
        say("resource "+hex(k.resource)+" config "+hex(h.config)+" body stream "+streamText(bodyStream(s,k.resource))+" body "+hex(bodyData(s,k.resource))+" owned "+std::to_string(state.owned.size())+(k.streamed?" (streamed by humanload: no reference held)":""));
        for(const auto& hold:k.held)say("held "+hold.what+" "+hex(hold.object)+" references "+std::to_string(refs(s,hold.object)));
        for(const auto& l:k.slots)say("reference "+l.what+" "+pointerField(s,l.at)+(l.set?" (set by higgsrestore)":""));
        weaponsReport(s,b,k,{HiggsRifle,HiggsKnife,0},log,"higgs");
        {const auto missing=weaponsMissing(s,b,{HiggsRifle,HiggsKnife,0});
         say("realization: weapon ids [0x3c 0x4e 0x0] (the Higgs weapon component lists them itself, 0x2fcf7e0)"+(missing.empty()?std::string("; nothing missing"):"; MISSING: "+missing));
         say(missing.empty()?"realization ready: higgsat would not be refused for the weapons":"realization NOT ready: "+missing);}
        return;}
    higgsRequire(rapi.addRef&&rapi.release&&rapi.poke&&api.allocate&&api.free,"reference/memory callbacks missing");
    if(c.verb==Verb::HiggsKeep){
        higgsRequire(!state.kept&&state.owned.empty(),"something kept/owned already; release and drop first");
        KeptHiggs h;auto& k=h.refs;
        for(const auto& u:readUnits(s,b))if(u.vtable==HiggsUnitVtable){higgsRequire(!k.resource,"multiple Higgs resources");k.resource=u.resource;k.uuid=u.uuid;}
        higgsRequire(k.resource&&reflectedType(s,b,k.resource)==HiggsResourceType,"no exact loaded Higgs resource");
        k.resourceVtable=rvaOf(s,b,k.resource);const auto p=higgsPool(s,b,k);
        const auto* mission=p.alive();
        higgsRequire(mission&&api.find&&api.find(mission->id)==mission->actor,"keep needs the replay's live native Higgs actor");
        h.config=get<uint64_t>(s,mission->actor+0x180);h.locator=get<uint64_t>(s,mission->actor+game::GameActor::Locator);
        higgsRequire(reflectedType(s,b,h.config)==HiggsConfigType&&rvaOf(s,b,h.config)==HiggsConfigVtable,"no exact arena config");
        higgsRequire(s.read(h.config+0x40,h.lives.data(),12)&&s.read(mission->actor+0x16c,&h.stamina,4)&&h.stamina>0&&h.stamina<100000000,"phase life/stamina unreadable");
        for(auto life:h.lives)higgsRequire(std::isfinite(life)&&life>0&&life<1e8,"invalid phase life");
        higgsBody(s,b,k.resource);k.body=bodyData(s,k.resource);
        try{
            higgsHold(s,b,h,api,k.resource,"unit resource");higgsHold(s,b,h,api,h.config,"config");higgsHold(s,b,h,api,k.body,"body data");
            for(auto off:{BodyEntityResource,BodySecondResource})higgsHold(s,b,h,api,get<uint64_t>(s,k.body+off),"body resource "+hex(off),k.body,k.body+off);
            const auto entity=get<uint64_t>(s,k.body+BodyEntityResource);
            for(auto off:{0x48u,0x58u,0x68u,0x138u,0x140u,0x148u})higgsHold(s,b,h,api,get<uint64_t>(s,entity+off),"entity dependency "+hex(off),entity,entity+off);
            higgsArray(s,b,h,api,entity,EntityComponents,true);
            for(auto off:{0x20u,0x30u,0x50u})higgsArray(s,b,h,api,h.config,off,true);
            for(auto off:{0x78u,0x88u})higgsArray(s,b,h,api,h.config,off,false);
            higgsSame(s,b,h,true);
        }catch(...){for(auto it=k.held.rbegin();it!=k.held.rend();++it)rapi.release(it->object);throw;}
        // His weapon parameters come and go with the replay's file: held with what they reference.
#ifndef MUTANT_HIGGS_WEAPON_KEEP
        weaponsKeep(s,b,k,{HiggsRifle,HiggsKnife,0},rapi,log,HiggsKeep);
#endif
        state.kept=std::move(h);say("ready: "+std::to_string(state.kept->refs.held.size())+" objects held, "+std::to_string(state.kept->refs.slots.size())+" reference slots, "+std::to_string(state.kept->arrays.size())+" arrays; mission actor untouched");return;}
    higgsRequire(state.kept.has_value(),"nothing kept; higgskeep in replay 34 first, or humanload higgs");
    auto& h=*state.kept;auto& k=h.refs;
#ifndef MUTANT_HIGGS_STREAMED
    // humanload's objects hold no reference and need no restore; humanunload gives them back.
    higgsRequire(!k.streamed||c.verb==Verb::HiggsAt,"the Higgs unit was streamed by humanload: humanunload gives it back");
#endif
    if(c.verb==Verb::HiggsDrop){
#ifndef MUTANT_HIGGS_DROP_LIVE
        higgsRequire(state.owned.empty(),"owned actor remains; higgsrelease first");
#endif
        higgsSame(s,b,h,false);
        WarriorUnits units;higgsRequire(warriorUnits(s,b,k.resource,k.uuid,units),"unreadable unit list");
        // Restored references are shared with the unit: even a foreign live actor prevents clearing them.
#ifndef MUTANT_HIGGS_DROP_LIVE
        higgsRequire(!units.live,"a live Higgs still uses this resource");
#endif
        if(k.listed&&units.unit){
            higgsRequire(rapi.unlist&&get<uint64_t>(s,b+game::GameActorManager::Slot)==k.manager,"restored unit manager changed");higgsSame(s,b,h,true);
            rapi.unlist(k.resource);WarriorUnits after;
#ifndef MUTANT_HIGGS_UNLIST
            higgsRequire(warriorUnits(s,b,k.resource,k.uuid,after)&&!after.unit,"unit removal not verified; holds retained");
#endif
        }
        // The weapon parameters registered here leave the table before anything they name is given back.
#ifndef MUTANT_HIGGS_WEAPON_DROP
        if(const auto why=weaponsDrop(s,b,k,rapi,log,HiggsDrop);!why.empty())throw std::runtime_error(why);
#endif
        for(auto& a:h.arrays)if(a.set){
            higgsRequire(get<uint64_t>(s,a.owner+a.offset+8)==a.data&&get<uint32_t>(s,a.owner+a.offset)==a.count,"restored array changed; holds retained");
            uint8_t empty[16]{};rapi.poke(a.owner+a.offset,empty,16);
            higgsRequire(!get<uint64_t>(s,a.owner+a.offset+8)&&!get<uint32_t>(s,a.owner+a.offset),"array clear not verified");
            if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);rapi.release(o);}
            api.free(a.data);a.set=false;a.data=0;a.count=0;a.bytes.clear();}
        for(auto& l:k.slots)if(l.set){uint64_t now=0;const auto status=slotNow(s,b,k,l,now);
            if(status==SlotNow::Restorable){l.set=false;continue;}
            higgsRequire(status==SlotNow::Kept,"restored slot changed; holds retained");
            const uint64_t none=0;rapi.poke(l.at,&none,8);higgsRequire(!get<uint64_t>(s,l.at),"slot clear not verified");rapi.release(l.object);l.set=false;}
        for(auto it=k.held.rbegin();it!=k.held.rend();++it){
            higgsRequire(rvaOf(s,b,it->object)==it->vtable&&refs(s,it->object),"held object changed; left alone");rapi.release(it->object);it->object=0;}
        state.kept.reset();say("unit removed, restored references/arrays undone, holds returned");return;}
    higgsSame(s,b,h,false);
    if(c.verb==Verb::HiggsRestore){
        higgsRequire(state.owned.empty()&&rapi.list&&rapi.link,"owned actor or missing listing/link callback");
        WarriorUnits units;higgsRequire(warriorUnits(s,b,k.resource,k.uuid,units),"unreadable unit list");
#ifndef MUTANT_HIGGS_UUID
        higgsRequire(units.sameUuid==(units.unit?1u:0u),"another resource has the held UUID");
#endif
        higgsRequire(get<uint64_t>(s,k.resource+BodyStream),"null body stream handle");
        // Arrays first: mandatory inputs use new engine storage after the replay frees the old storage.
        for(auto& a:h.arrays){const auto n=get<uint32_t>(s,a.owner+a.offset);const auto data=get<uint64_t>(s,a.owner+a.offset+8);
            if(!n&&!data&&a.count){
                const auto buffer=api.allocate(a.bytes.size());higgsRequire(buffer,"array allocation failed");
                std::vector<uint64_t> added;bool installed=false;
                try{
                    rapi.poke(buffer,a.bytes.data(),a.bytes.size());std::vector<uint8_t> read(a.bytes.size());
                    higgsRequire(s.read(buffer,read.data(),read.size())&&read==a.bytes,"array buffer write not verified");
                    if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);
                        const auto before=refs(s,o);rapi.addRef(o);higgsRequire(refs(s,o)==before+1,"array element reference not verified");added.push_back(o);}
                    struct {uint32_t count,capacity;uint64_t data;} header{a.count,a.count,buffer};
                    rapi.poke(a.owner+a.offset,&header,16);
                    installed=get<uint64_t>(s,a.owner+a.offset+8)==buffer&&get<uint32_t>(s,a.owner+a.offset)==a.count;
                    higgsRequire(installed,"array header write not verified");a.data=buffer;a.set=true;
                }catch(...){if(!installed){for(auto it=added.rbegin();it!=added.rend();++it)rapi.release(*it);api.free(buffer);}throw;}
                say("array "+hex(a.offset)+" rebuilt in engine storage, count "+std::to_string(a.count));
            }else if(a.pointers)for(uint32_t i=0;i<a.count;++i){uint64_t o=0;std::memcpy(&o,a.bytes.data()+8*i,8);
                if(get<uint64_t>(s,data+8*i)==o)continue;
                higgsSetSlot(s,rapi,data+8*i,o);k.slots.push_back({a.owner,data+8*i,o,"restored array element",true,a.offset,a.data,a.count});}}
        for(auto& l:k.slots){uint64_t now=0;if(slotNow(s,b,k,l,now)!=SlotNow::Restorable)continue;
            higgsSetSlot(s,rapi,l.at,l.object);l.set=true;say(l.what+" restored");}
        higgsSame(s,b,h,true);
        if(!bodyStream(s,k.resource))rapi.link(k.resource+BodyStream,k.body);
        higgsRequire(bodyStream(s,k.resource)!=0,"body relink not verified; no unit listed");
        // His weapon parameters before the unit: higgsat refuses while one is missing.
#ifndef MUTANT_HIGGS_WEAPON_RESTORE
        if(const auto why=weaponsRestore(s,b,k,rapi,c.mode==1?WeaponEntity::Held:WeaponEntity::None,log,HiggsRestore);!why.empty())say("weapons: "+why+"; higgsat refuses while a weapon id has no complete parameter");
#endif
        if(!units.unit){k.listed=true;k.manager=get<uint64_t>(s,b+game::GameActorManager::Slot);rapi.list(k.resource);}
        const auto p=higgsPool(s,b,k);say("unit "+hex(p.units.unit)+" pool "+std::to_string(p.units.pool)+" live "+std::to_string(p.live())+" body stream "+streamText(bodyStream(s,k.resource))+"; higgskept until loaded");return;}
}
}
