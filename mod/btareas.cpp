#include "btareas.h"
#include "image.h"
#include "codepins.h"
#include "weather.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::btareas {
namespace {
constexpr uint64_t MaxUserAddr=0x800000000000ULL;
constexpr uint64_t MaxImageSpan=0x8000000ULL;

template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){
    return at&&at<MaxUserAddr&&s.read(at,&out,sizeof out);
}
bool finite(const Vec3& v){
    for(double x:v)if(!std::isfinite(x)||std::fabs(x)>MaxCoordinate)return false;
    return true;
}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
std::string num(double v){std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<v;return o.str();}
std::string uuidText(const Uuid& u){
    std::ostringstream o;o<<std::hex<<std::setfill('0');
    for(uint8_t b:u)o<<std::setw(2)<<unsigned(b);
    return o.str();
}
std::string cstr(const discovery::Sampler& s,uint64_t at){
    std::string out;if(!at||at>=MaxUserAddr)return out;
    for(size_t i=0;i<200;++i){char c=0;if(!s.readOnce(at+i,&c,1)||!c)break;out+=(c>=32&&c<127)?c:'?';}
    return out;
}
double dist2D(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
bool nearVec(const Vec3& a,const Vec3& b){
    for(size_t i=0;i<3;++i)if(std::fabs(a[i]-b[i])>1e-3)return false;
    return true;
}
bool parseDouble(const std::string& tok,double& out){
    try{size_t pos=0;double v=std::stod(tok,&pos);if(pos!=tok.size()||!std::isfinite(v))return false;out=v;return true;}
    catch(...){return false;}
}
bool parseU32(const std::string& tok,uint32_t& out){
    if(tok.empty()||tok.size()>10||tok.find_first_not_of("0123456789")!=std::string::npos)return false;
    try{unsigned long v=std::stoul(tok);if(v>0xfffffffful)return false;out=uint32_t(v);return true;}
    catch(...){return false;}
}
uint64_t tableType(const discovery::Sampler& s,uint64_t vt){
    uint64_t fn=0;uint8_t code[8]{};int32_t disp=0;
    if(vt<s.base||s.base.offset(vt)>=MaxImageSpan||!rd(s,vt,fn)
       ||fn<s.base||s.base.offset(fn)>=MaxImageSpan||!s.read(fn,code,8)
       ||code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return 0;
    std::memcpy(&disp,code+3,4);
    const uint64_t t=uint64_t(int64_t(fn)+7+disp);
    return (t>=s.base&&s.base.offset(t)<MaxImageSpan)?(t-s.base):0;
}
struct StreamLinkInfo {
    bool readable=false;
    uint64_t handle=0,entry=0,object=0,locationPtr=0;
    uint8_t flags=0;
    uint32_t links=0;
    std::string location;
    Uuid target{};
};
StreamLinkInfo readStreamLink(const discovery::Sampler& s,uint64_t ref){
    StreamLinkInfo info;uint64_t word=0;
    if(!rd(s,ref,info.handle))return info;
    info.readable=true;
    if(!info.handle)return info;
    if(!rd(s,info.handle,info.entry)||!rd(s,info.handle+8,word)){info.readable=false;return info;}
    info.flags=uint8_t(word>>52);
    if(info.entry){
        if(!rd(s,info.entry,info.locationPtr)||!rd(s,info.entry+EntryUuid,info.target)
           ||!rd(s,info.entry+EntryObject,info.object)||!rd(s,info.entry+EntryLinks,info.links)){
            info.readable=false;return info;}
        info.location=cstr(s,info.locationPtr);
    }
    return info;
}
bool readCollectionObjects(const discovery::Sampler& s,uint64_t collection,std::vector<uint64_t>& out){
    int32_t n=0;uint64_t arr=0;out.clear();
    if(!rd(s,collection+CollectionCount,n)||n<0||n>8192||!rd(s,collection+CollectionArray,arr)||(n&&!arr))return false;
    out.resize(size_t(n));
    return !n||s.readStrict(arr,out.data(),8*size_t(n));
}
void dumpStreamHolders(const discovery::Sampler& s,std::ostream& out,const std::vector<std::pair<uint64_t,std::string>>& wanted){
    if(wanted.empty())return;
    uint64_t sm=0,buckets=0;uint32_t size=0;
    if(!rd(s,s.base+StreamManagerSlot,sm)||!sm||!rd(s,sm+StreamMap,buckets)||!rd(s,sm+StreamMapSize,size)||!buckets||size>(1u<<20)){
        out<<"BTINV streaming map unreadable\n";return;}
    unsigned entries=0,collections=0,found=0;
    for(uint32_t b=0;b<size;++b){
        uint32_t hash=0;int32_t n=0;uint64_t list=0;
        const uint64_t bucket=buckets+uint64_t(b)*BucketSize;
        if(!s.readOnce(bucket,&hash,4)||!hash||!rd(s,bucket+BucketCount,n)||n<=0||n>4096||!rd(s,bucket+BucketEntries,list)||!list)continue;
        for(int32_t i=0;i<n;++i){
            uint64_t entry=0,obj=0,vt=0,loc=0;Uuid target{};
            if(!rd(s,list+8*uint64_t(i),entry)||!entry||!rd(s,entry+EntryObject,obj))continue;
            ++entries;if(!obj||!rd(s,obj,vt))continue;
            std::vector<uint64_t> all;
            const bool isCol=(vt==s.base+CollectionClass)&&readCollectionObjects(s,obj,all);
            if(isCol)++collections;
            for(const auto& w:wanted){
                int idx=-2;
                if(obj==w.first)idx=-1;
                else if(isCol){for(size_t k=0;k<all.size();++k)if(all[k]==w.first){idx=int(k);break;}}
                if(idx==-2)continue;
                rd(s,entry,loc);rd(s,entry+EntryUuid,target);++found;
                out<<"BTINV holder: "<<w.second<<" "<<hex(w.first)
                   <<(idx<0?" is the object of":" is object "+std::to_string(idx)+" of collection "+hex(obj)+" of")
                   <<" entry "<<hex(entry)<<" Location \""<<cstr(s,loc)<<"\" UUID "<<uuidText(target)<<"\n";
            }
        }
    }
    out<<"BTINV streaming map: "<<size<<" buckets, "<<entries<<" entries, "<<collections<<" collections, "<<found<<" holder(s) found\n";
}
bool matchUnitClass(const discovery::Sampler& s,uint64_t unit,uint64_t vt,Kind& kind){
    if(vt==s.base+game::DSGazerGameActorUnit::Vtable){kind=Kind::Gazer;return true;}
    if(vt==s.base+game::DSCatcherJellyfishGameActorUnit::Vtable){kind=Kind::Jellyfish;return true;}
    // Support derived unit classes if the base vtable's reflected type descriptor is readable.
    const uint64_t gazerBase=tableType(s,s.base+game::DSGazerGameActorUnit::Vtable);
    if(gazerBase&&isDerivedFrom(s,unit,gazerBase)){kind=Kind::Gazer;return true;}
    const uint64_t jellyBase=tableType(s,s.base+game::DSCatcherJellyfishGameActorUnit::Vtable);
    if(jellyBase&&isDerivedFrom(s,unit,jellyBase)){kind=Kind::Jellyfish;return true;}
    return false;
}
}

const char* kindName(Kind k){
    switch(k){case Kind::Gazer:return "gazer";case Kind::Jellyfish:return "jellyfish";case Kind::Hands:return "hands";}
    return "unknown";
}
bool isCleanup(Verb v){return v==Verb::AreaDrop||v==Verb::Release;}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;
    for(std::string t;in>>t;)w.push_back(t);
    if(w.size()<2)return std::nullopt;
#ifndef MUTANT_BTAREA_STAMP
    if(stamp.empty()||w.back()!=stamp)return std::nullopt;
#else
    (void)stamp;
#endif
    w.pop_back();
    if(w.empty())return std::nullopt;
    Command c;
    if(w[0]=="btinv"){if(w.size()!=1)return std::nullopt;c.verb=Verb::Inv;return c;}
    if(w[0]=="btarea_state"){if(w.size()!=1)return std::nullopt;c.verb=Verb::AreaState;return c;}
    if(w[0]=="btarea_drop"){if(w.size()!=1)return std::nullopt;c.verb=Verb::AreaDrop;return c;}
    if(w[0]=="btrelease"){if(w.size()!=1)return std::nullopt;c.verb=Verb::Release;return c;}
    if(w[0]=="btarea"){
        if(w.size()<5||w.size()>8)return std::nullopt;
        c.verb=Verb::Area;
        double x=0,y=0,z=0,r=0;
        if(!parseDouble(w[1],x)||!parseDouble(w[2],y)||!parseDouble(w[3],z)||!parseDouble(w[4],r))return std::nullopt;
        c.at={x,y,z};c.radius=float(r);
#ifndef MUTANT_BTAREA_BOUNDS
        if(!finite(c.at)||!std::isfinite(c.radius)||c.radius<MinRadius||c.radius>MaxRadius)return std::nullopt;
#endif
        bool seenDensity=false;
        for(size_t i=5;i<w.size();++i){
            if(w[i]=="move"){if(c.move)return std::nullopt;c.move=true;}
            else if(w[i]=="force"){if(c.force)return std::nullopt;c.force=true;}
            else if(!seenDensity){
                uint32_t d=0;if(!parseU32(w[i],d))return std::nullopt;
#ifndef MUTANT_BTAREA_BOUNDS
                if(d>MaxDensity)return std::nullopt;
#endif
                c.density=d;seenDensity=true;
            }else return std::nullopt;
        }
        return c;
    }
    if(w[0]=="btat"){
        if(w.size()<5||w.size()>6)return std::nullopt;
        c.verb=Verb::At;
        if(w[1]=="gazer")c.kind=Kind::Gazer;
        else if(w[1]=="jellyfish")c.kind=Kind::Jellyfish;
        else if(w[1]=="hands"||w[1]=="hunter")c.kind=Kind::Hands;
        else return std::nullopt;
        double x=0,y=0,z=0;
        if(!parseDouble(w[2],x)||!parseDouble(w[3],y)||!parseDouble(w[4],z))return std::nullopt;
        c.at={x,y,z};
#ifndef MUTANT_BTAREA_BOUNDS
        if(!finite(c.at))return std::nullopt;
#endif
        if(w.size()==6){if(w[5]!="force")return std::nullopt;c.force=true;}   // accepted and ignored
        return c;
    }
    return std::nullopt;
}

std::string refusal(const Gate& g,Verb v){
#ifndef MUTANT_BTAREA_LAB
    if(!g.lab&&!g.job)return "needs puppet_probe and command files (or a job caller)";
#endif
#ifndef MUTANT_BTAREA_THREAD
    if(!g.thread)return "not on the game thread";
#endif
#ifndef MUTANT_BTAREA_LOADED
    if(!g.loaded)return "no settled loaded world";
#endif
    if(v!=Verb::Inv&&v!=Verb::AreaState&&!isCleanup(v)){
#ifndef MUTANT_BTAREA_WORLD_GATE
        if(!g.inWorld)return "not in the world (loading, cutscene or room)";
        if(g.inEvent)return "in a game event";
        if(g.riding)return "riding a vehicle";
#endif
    }
    (void)g;(void)v;
    return {};
}

uint64_t reflectedType(const discovery::Sampler& s,uint64_t object){
    uint64_t vt=0;return (object&&rd(s,object,vt))?tableType(s,vt):0;
}

bool isDerivedFrom(const discovery::Sampler& s,uint64_t object,uint64_t baseTypeRva){
    const uint64_t objType=reflectedType(s,object);
    if(!objType||!baseTypeRva)return false;
    if(objType==baseTypeRva)return true;
#ifdef MUTANT_BTAREA_DERIVED_SCENE
    return false;
#else
    uint16_t id=0,baseId=0,baseRange=0;
    if(!rd(s,s.base+objType+game::RTTI::TypeId,id)||!rd(s,s.base+baseTypeRva+game::RTTI::TypeId,baseId)
       ||!rd(s,s.base+baseTypeRva+game::RTTI::TypeRange,baseRange))return false;
    return id>=baseId&&uint32_t(id)<=uint32_t(baseId)+uint32_t(baseRange);
#endif
}

bool weatherPins(const discovery::Sampler& s){
#ifdef MUTANT_BTAREA_PINS
    (void)s;return true;
#else
    return codepins::check(s,weather::pinTable(codepins::buildName(s))).empty();   // the wrappers, or the Xbox build's core
#endif
}

bool actorPins(const discovery::Sampler& s){
#ifdef MUTANT_BTAREA_PINS
    (void)s;return true;
#else
    static const codepins::Table expected={
        {"actor insertion",GenericInsertFn,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
        {"actor lookup",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        // Xbox: 0x22f8df0 inlined and the manager loaded from its slot (rcx unused): the mod's (manager, &id) call still fits
        {"actor release",ActorReleaseFn,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}}};
    return codepins::check(s,expected).empty();
#endif
}

bool inClearedSphere(const std::vector<std::array<float,4>>& spheres,const Vec3& at){
    for(const auto& sp:spheres){
        if(!std::isfinite(sp[0])||!std::isfinite(sp[1])||!std::isfinite(sp[2])||!(sp[2]>0.f))continue;
        if(std::hypot(at[0]-double(sp[0]),at[1]-double(sp[1]))<=double(sp[2]))return true;
    }
    return false;
}

Snapshot readSnapshot(const discovery::Sampler& s){
    Snapshot snap;
    rd(s,s.base+WeatherStateSlot,snap.weatherState);
    if(rd(s,s.base+game::GazerManager::Slot,snap.gazerManager)&&snap.gazerManager){
        uint64_t vt=0;
        if(rd(s,snap.gazerManager,vt)&&vt>=s.base&&s.base.offset(vt)<MaxImageSpan)snap.gazerManagerVtable=vt-s.base;
        snap.gazerManagerType=reflectedType(s,snap.gazerManager);
        rd(s,snap.gazerManager+game::GazerManager::Timefall,snap.timefall);
        rd(s,snap.gazerManager+GazerSampledPos,snap.sampledPos);
        rd(s,snap.gazerManager+game::GazerManager::IdCount,snap.liveGazerIds);
        std::vector<uint64_t> activeList;
        int32_t actN=0;uint64_t actArr=0;
        if(rd(s,snap.gazerManager+game::GazerManager::Active,actN)&&actN>0&&uint32_t(actN)<=MaxAreas
           &&rd(s,snap.gazerManager+GazerActiveAreaArray,actArr)&&actArr){
            activeList.resize(size_t(actN));
            if(!s.read(actArr,activeList.data(),8*size_t(actN)))activeList.clear();
        }
        int32_t regN=0;uint64_t regArr=0;
        if(rd(s,snap.gazerManager+game::GazerManager::AreaCount,regN)&&regN>=0&&uint32_t(regN)<=MaxAreas
           &&rd(s,snap.gazerManager+game::GazerManager::Areas,regArr)&&(regN==0||regArr)){
            snap.readable=true;
            for(int32_t i=0;i<regN;++i){
                uint64_t a=0,avt=0;
                if(!rd(s,regArr+8*uint64_t(i),a)||!a)continue;
                BtAreaInfo info;info.address=a;
                if(rd(s,a,avt)&&avt>=s.base&&s.base.offset(avt)<MaxImageSpan)info.vtable=avt-s.base;
                info.typeRva=reflectedType(s,a);
                info.sceneDerived=(info.vtable==SceneClass||isDerivedFrom(s,a,SceneTypeDesc));   // SceneResource (0x3d15558) is not a Scene
                info.active=std::find(activeList.begin(),activeList.end(),a)!=activeList.end();
                rd(s,a+AreaPosition,info.position);
                rd(s,a+AreaRadius,info.radius);
                rd(s,a+AreaFlag,info.flag);
                rd(s,a+AreaUuid,info.uuid);
                if(info.sceneDerived){
                    rd(s,a+AreaStream,info.stream);
                    rd(s,a+AreaActive,info.sceneActive);
                    const auto objLink=readStreamLink(s,a+AreaObjectsRef);
                    if(objLink.readable&&objLink.entry){info.objectsLocation=objLink.location;info.objectsUuid=objLink.target;}
                }
                snap.areas.push_back(std::move(info));
            }
        }
    }
    if(rd(s,s.base+game::HunterManager::Slot,snap.hunterManager)&&snap.hunterManager){
        uint64_t vt=0;
        if(rd(s,snap.hunterManager,vt)&&vt>=s.base&&s.base.offset(vt)<MaxImageSpan)snap.hunterManagerVtable=vt-s.base;
        snap.hunterManagerType=reflectedType(s,snap.hunterManager);
        rd(s,snap.hunterManager+game::HunterManager::CrowdWeak,snap.hunterCrowd);
    }
    if(rd(s,s.base+game::DSCatcherJellyfishManager::Slot,snap.jellyfishManager)&&snap.jellyfishManager){
        uint64_t vt=0;
        if(rd(s,snap.jellyfishManager,vt)&&vt>=s.base&&s.base.offset(vt)<MaxImageSpan)snap.jellyfishManagerVtable=vt-s.base;
        snap.jellyfishManagerType=reflectedType(s,snap.jellyfishManager);
    }
    if(rd(s,s.base+game::DSCatcherManager::Slot,snap.catcherManager)&&snap.catcherManager){
        int32_t terr=0,cn=0;uint64_t carr=0;
        if(rd(s,snap.catcherManager+game::DSCatcherManager::TerritoryCount,terr)&&terr>=0)snap.territories=uint32_t(terr);
        if(rd(s,snap.catcherManager+game::DSCatcherManager::ClearedCount,cn)&&cn>0&&uint32_t(cn)<=MaxCleared
           &&rd(s,snap.catcherManager+game::DSCatcherManager::Cleared,carr)&&carr){
            snap.clearedSpheres.resize(size_t(cn));
            if(!s.read(carr,snap.clearedSpheres.data(),16*size_t(cn)))snap.clearedSpheres.clear();
        }
    }
    if(rd(s,s.base+game::GameActorManager::Slot,snap.actorManager)&&snap.actorManager){
        const auto list=census::Census::take(s,s.base);   // the actor census's one walk and bound (census.h)
        if(list.readable()&&!list.units().empty()){
            snap.readable=true;
            for(const auto& e:list.units()){
                const uint64_t u=e.address,vt=e.vtable;Kind kind=Kind::Gazer;
                if(!u||!e.vtableKnown)continue;
                if(!matchUnitClass(s,u,vt,kind))continue;
                BtUnitInfo info;info.kind=kind;info.unit=u;
                if(vt>=s.base&&s.base.offset(vt)<MaxImageSpan){
                    info.vtable=vt-s.base;
                    uint64_t ins=0,kfn=0;
                    if(rd(s,vt+UnitInsertSlot,ins)&&ins>=s.base&&s.base.offset(ins)<MaxImageSpan)info.insertRva=ins-s.base;
                    if(rd(s,vt+UnitKindSlot,kfn)&&kfn>=s.base&&s.base.offset(kfn)<MaxImageSpan)info.kindFnRva=kfn-s.base;
                }
                info.typeRva=reflectedType(s,u);
                rd(s,u+game::GameActorUnit::FirstId,info.first);
                rd(s,u+game::GameActorUnit::ActorCount,info.pool);
                rd(s,u+game::GameActorUnit::Resource,info.resource);
                if(info.resource){
                    uint64_t rvt=0;
                    if(rd(s,info.resource,rvt)&&rvt>=s.base&&s.base.offset(rvt)<MaxImageSpan)info.resourceVtable=rvt-s.base;
                    info.resourceTypeRva=reflectedType(s,info.resource);
                    rd(s,info.resource+game::BtUnitResource::Pool,info.maxInstances);
                    rd(s,info.resource+game::BtUnitResource::Entities,info.maxEntities);
                    rd(s,info.resource+game::BtUnitResource::Original,info.resourceUuid);
                    const auto sl=readStreamLink(s,info.resource+game::BtUnitResource::Body);
                    if(sl.readable){
                        info.streamFlags=sl.flags;info.bodyObject=sl.object;
                        info.bodyLocation=sl.location;info.bodyUuid=sl.target;
                    }
                }
                uint64_t actors=0;
                if(info.pool<=MaxPool&&rd(s,u+game::GameActorUnit::Actors,actors)&&actors){
                    for(uint32_t j=0;j<info.pool;++j){
                        uint64_t a=0;uint8_t live=0;uint32_t lod=0;
                        if(!rd(s,actors+8*uint64_t(j),a)||!a)continue;
                        if(!rd(s,a+game::GameActor::Live,live))continue;
                        if(live){
                            ++info.live;
                            if(rd(s,a+game::GameActor::Lod,lod)&&lod>=2)++info.realized;
                            if(!info.firstActor){
                                info.firstActor=a;uint64_t avt=0,setup=0;
                                if(rd(s,a,avt)&&avt>=s.base&&s.base.offset(avt)<MaxImageSpan){
                                    info.firstActorVtable=avt-s.base;
                                    if(rd(s,avt+ActorSetupSlot,setup)&&setup>=s.base&&s.base.offset(setup)<MaxImageSpan)info.firstActorSetupRva=setup-s.base;
                                }
                            }
                        }else if(!info.freeActor){
                            info.freeActor=a;uint64_t avt=0,setup=0;
                            if(rd(s,a,avt)&&avt>=s.base&&s.base.offset(avt)<MaxImageSpan){
                                info.freeActorVtable=avt-s.base;
                                if(rd(s,avt+ActorSetupSlot,setup)&&setup>=s.base&&s.base.offset(setup)<MaxImageSpan)info.freeActorSetupRva=setup-s.base;
                            }
                        }
                    }
                }
                snap.units.push_back(std::move(info));
            }
        }
    }
    return snap;
}

bool Holder::checkWorld(const discovery::Sampler& s,uint64_t porter,bool loaded,const Log& log){
#ifdef MUTANT_BTAREA_WORLD_RESET
    (void)s;(void)porter;(void)loaded;(void)log;return false;
#else
    uint64_t gm=0,am=0;
    rd(s,s.base+game::GazerManager::Slot,gm);
    rd(s,s.base+game::GameActorManager::Slot,am);
    const bool hadState=area_.active||!owned_.empty()||raise_.resource;
    const bool changed=!loaded||(porter_&&porter&&porter!=porter_)||(gazerManager_&&gm&&gm!=gazerManager_)
                       ||(actorManager_&&am&&am!=actorManager_);
    if(changed&&hadState){
        const size_t nOwned=owned_.size();
        const bool hadArea=area_.active;
        area_=ActiveArea{};owned_.clear();raise_=EntityRaise{};++worldResets_;
        if(log)log("BTAREA world changed: forgot "+std::string(hadArea?"the rain area":"no area")
                   +", "+std::to_string(nOwned)+" owned BT actor(s) (never released in the new world) and any R+0x24 raise (not written back)\n");
    }
    if(loaded&&porter){porter_=porter;if(gm)gazerManager_=gm;if(am)actorManager_=am;}
    else if(!loaded){porter_=0;gazerManager_=0;actorManager_=0;}
    return changed&&hadState;
#endif
}

std::string Holder::stateText(const discovery::Sampler& s) const {
    const auto snap=readSnapshot(s);
    size_t actAreas=0;for(const auto& a:snap.areas)if(a.active)++actAreas;
    std::ostringstream o;
    o<<"BTAREA state: area "<<(area_.active?"active":"off");
    if(area_.active){
        o<<" at "<<num(area_.at[0])<<","<<num(area_.at[1])<<","<<num(area_.at[2])<<" r="<<num(area_.radius)
         <<" density="<<area_.density<<" coveringArea="<<hex(area_.area)
         <<" renewals="<<rainRenewals_;
    }
    o<<"; owned="<<owned_.size()<<"; live G+0x238="<<unsigned(snap.timefall)
     <<" areas="<<snap.areas.size()<<" active="<<actAreas<<" liveGazerIds="<<snap.liveGazerIds
     <<" hunterCrowd="<<hex(snap.hunterCrowd)<<" resets="<<worldResets_;
    if(raise_.resource)o<<" gazerR+0x24 raised "<<raise_.original<<"->"<<raise_.written<<" on "<<hex(raise_.resource);
    o<<"\n";
    return o.str();
}

bool Holder::spawnOne(const discovery::Sampler& s,const Snapshot& snap,Kind kind,const Vec3& at,bool fromArea,const Api& api,const Log& log){
    auto refuse=[&](const std::string& why){if(log)log(std::string("BTAT ")+kindName(kind)+" refused: "+why+"\n");return false;};
    if(kind==Kind::Hands){
#ifndef MUTANT_BTAREA_HANDS_REFUSE
        return refuse("not verified: no hunter ('hands') crowd spawn call is known in ds.exe (inferred manager H="+hex(snap.hunterManager)
                      +", +0x140="+hex(snap.hunterCrowd)+"); nothing written");
#endif
    }
    if(!actorPins(s))return refuse("pinned actor prologues (0x2dcff20 / 0x22fa980 / 0x22fbd10) differ from build 13300582");
    if(!api.insert||!api.findActor||!api.releaseActor)return refuse("no native actor adapter");
    const BtUnitInfo* unit=nullptr;
    for(const auto& u:snap.units){
        if(u.kind!=kind)continue;
        if(u.live<u.pool){unit=&u;break;}
        if(!unit)unit=&u;
    }
    if(!unit)return refuse(std::string("no loaded ")+kindName(kind)+" unit in actor manager M="+hex(snap.actorManager)+" (enter a BT area or load its resource)");
    if(unit->live>=unit->pool||!unit->freeActor)return refuse(std::string(kindName(kind))+" unit "+hex(unit->unit)+" pool full ("+std::to_string(unit->live)+"/"+std::to_string(unit->pool)+")");
#ifndef MUTANT_BTAREA_UNIT_SLOT
    if(unit->insertRva!=GenericInsertFn)return refuse(std::string(kindName(kind))+" unit "+hex(unit->unit)+" vt[+0x28] is "+hex(unit->insertRva)+", not generic insertion 0x2dcff20");
#endif
#ifndef MUTANT_BTAREA_BODY_STREAM
    if(!(unit->streamFlags&0x80)||!unit->bodyObject)
        return refuse(std::string(kindName(kind))+" unit resource "+hex(unit->resource)+" body stream R+0x38 is not loaded (flags "+hex(unit->streamFlags)+", object "+hex(unit->bodyObject)+")");
#endif
#ifndef MUTANT_BTAREA_SETUP
    // The setups read in ds.exe test the locator for null: gazer 0x2994b40 (0x2994b8b, 0x2994e60, 0x2994f54; with none it
    // takes the registered BT area that holds the point, else it is a gazer of the moment), jellyfish 0x29aad00 (0x29aad27).
    // Any other setup is not verified for a null locator.
    const uint64_t setup=kind==Kind::Gazer?game::CatcherNative::GazerSetup:game::CatcherNative::JellySetup;
    if(unit->freeActorSetupRva!=setup)
        return refuse("not verified: the free actor's setup vt[+0xb8] is "+hex(unit->freeActorSetupRva)+", not "+hex(setup)
                      +" (the one read in ds.exe for a null locator); nothing written");
#endif
    // A gazer gets the resource's DefaultConfig: with no config the setup takes StrayConfig (no locator, no area) and
    // sets flag bit 20, and the unit's update releases that stray gazer within seconds (live sk1, 2026-11-24).
    uint64_t config=0;
    if(kind==Kind::Gazer){
#ifndef MUTANT_BTAREA_STRAY
        if(!rd(s,unit->resource+GazerDefaultConfig,config)||!config)
            return refuse("the gazer resource's DefaultConfig (R+0x58) is null or unreadable; nothing written");
#endif
    }
    uint32_t outId=game::GameActor::NoActor;
    const bool ok=api.insert(unit->unit,at,config,outId);
    const uint32_t masked=outId&game::GameActor::NoActor;
    const uint64_t found=(ok&&masked!=game::GameActor::NoActor&&outId!=0)?api.findActor(outId):0;
    // Verify `found` is actually inside this exact unit's pool and live == 1.
    bool inPool=false;uint8_t live=0;
    if(found){
        uint64_t actors=0;
        if(rd(s,unit->unit+game::GameActorUnit::Actors,actors)&&actors){
            for(uint32_t j=0;j<unit->pool;++j){
                uint64_t a=0;if(rd(s,actors+8*uint64_t(j),a)&&a==found){inPool=true;break;}
            }
        }
        rd(s,found+game::GameActor::Live,live);
    }
#ifndef MUTANT_BTAREA_POOL_VERIFY
    if(!ok||!found||!inPool||live!=1){
        if(found)api.releaseActor(outId);
        return refuse("post-insert verification failed (ok="+std::to_string(ok)+" id="+hex(outId)
                      +" lookup="+hex(found)+" inPool="+std::to_string(inPool)+" live="+std::to_string(live)+")");
    }
#endif
    OwnedActor o;o.id=outId;o.kind=kind;o.actor=found;o.unit=unit->unit;o.resource=unit->resource;o.at=at;o.fromArea=fromArea;
    owned_.push_back(o);
    if(kind==Kind::Gazer)raiseEntities(s,*unit,api,log);
    if(log)log(std::string("BTAT ")+kindName(kind)+" created id="+hex(outId)+" actor="+hex(found)+" unit="+hex(unit->unit)
               +" at "+num(at[0])+","+num(at[1])+","+num(at[2])+"\n");
    return true;
}

bool Holder::releaseLedger(const discovery::Sampler& s,bool areaOnly,const Api& api,const Log& log){
    if(!actorPins(s)){if(log)log("BTRELEASE refused: pinned actor prologues differ from build 13300582\n");return false;}
    if(!api.findActor||!api.releaseActor){if(log)log("BTRELEASE refused: no native actor adapter\n");return false;}
    std::vector<OwnedActor> remaining;bool allOk=true;unsigned released=0;
    for(const auto& o:owned_){
        if(areaOnly&&!o.fromArea){remaining.push_back(o);continue;}
        const uint64_t before=api.findActor(o.id);
        if(!before){
            if(log)log("BTRELEASE "+std::string(kindName(o.kind))+" id="+hex(o.id)+" already gone from native lookup\n");
            ++released;continue;
        }
        const bool ret=api.releaseActor(o.id);
        const uint64_t after=api.findActor(o.id);
        uint8_t live=1;const bool readLive=rd(s,o.actor+game::GameActor::Live,live);
#ifndef MUTANT_BTAREA_RELEASE_VERIFY
        if(!ret||after!=0||(readLive&&live!=0)){
            allOk=false;remaining.push_back(o);
            if(log)log("BTRELEASE "+std::string(kindName(o.kind))+" id="+hex(o.id)+" NOT verified (ret="+std::to_string(ret)
                       +" lookupAfter="+hex(after)+" live="+std::to_string(live)+"): ownership kept\n");
            continue;
        }
#else
        (void)ret;(void)after;(void)readLive;(void)live;
#endif
        ++released;
        if(log)log("BTRELEASE "+std::string(kindName(o.kind))+" id="+hex(o.id)+" actor="+hex(o.actor)+" released and verified\n");
    }
    owned_=std::move(remaining);
    lowerEntities(s,api,log);
    if(!released&&allOk&&log)log("BTRELEASE nothing owned to release\n");
    return allOk;
}

bool Holder::run(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,const Command& c,const Gate& g,const Api& api,const Log& log){
    if(auto why=refusal(g,c.verb);!why.empty()){
        if(log)log("BTAREA refused: "+why+"\n");
        return false;
    }
    checkWorld(s,porter,g.loaded,log);

    if(c.verb==Verb::Inv){
        const auto snap=readSnapshot(s);
        std::ostringstream out;
        out<<"BTINV read only; G="<<hex(snap.gazerManager)<<" vt="<<hex(snap.gazerManagerVtable)<<" type="<<hex(snap.gazerManagerType)
           <<" timefall(G+0x238)="<<unsigned(snap.timefall)<<" sampledPos="<<num(snap.sampledPos[0])<<","<<num(snap.sampledPos[1])<<","<<num(snap.sampledPos[2])
           <<" liveGazerIds="<<snap.liveGazerIds<<" registeredAreas="<<snap.areas.size()<<"\n";
        out<<"BTINV H(hunter)="<<hex(snap.hunterManager)<<" vt="<<hex(snap.hunterManagerVtable)<<" type="<<hex(snap.hunterManagerType)
           <<" crowd(H+0x140)="<<hex(snap.hunterCrowd)<<"; J(jellyfish)="<<hex(snap.jellyfishManager)<<" vt="<<hex(snap.jellyfishManagerVtable)
           <<" type="<<hex(snap.jellyfishManagerType)<<"\n";
        out<<"BTINV C(catcher)="<<hex(snap.catcherManager)<<" territories="<<snap.territories<<" clearedSpheres="<<snap.clearedSpheres.size()
           <<"; W(weather)="<<hex(snap.weatherState)<<"; M(actor)="<<hex(snap.actorManager)<<" btUnits="<<snap.units.size()<<"\n";
        std::vector<std::pair<uint64_t,std::string>> holdersWanted;
        for(size_t i=0;i<snap.areas.size();++i){
            const auto& a=snap.areas[i];
            out<<"BTINV area["<<i<<"] "<<hex(a.address)<<" vt="<<hex(a.vtable)<<" type="<<hex(a.typeRva)
               <<" sceneDerived="<<(a.sceneDerived?"yes":"no")<<" active="<<(a.active?"yes":"no")
               <<" at="<<num(a.position[0])<<","<<num(a.position[1])<<","<<num(a.position[2])
               <<" r="<<num(a.radius)<<" flag29b="<<unsigned(a.flag)<<" uuid="<<uuidText(a.uuid);
            if(a.sceneDerived){
                out<<" stream="<<unsigned(a.stream)<<" sceneActive="<<unsigned(a.sceneActive)
                   <<" objects=\""<<a.objectsLocation<<"\" objUuid="<<uuidText(a.objectsUuid);
            }
            out<<"\n";
            if(a.flag||a.active)holdersWanted.push_back({a.address,"btArea["+std::to_string(i)+"]"});
        }
        for(size_t i=0;i<snap.units.size();++i){
            const auto& u=snap.units[i];
            out<<"BTINV unit["<<i<<"] "<<kindName(u.kind)<<" "<<hex(u.unit)<<" vt="<<hex(u.vtable)<<" type="<<hex(u.typeRva)
               <<" vt[+0x28]="<<hex(u.insertRva)<<(u.insertRva==GenericInsertFn?" (0x2dcff20)":"")
               <<" vt[+0x38]="<<hex(u.kindFnRva)<<" first="<<u.first<<" pool="<<u.pool<<" live="<<u.live<<" realized="<<u.realized
               <<" R="<<hex(u.resource)<<" Rvt="<<hex(u.resourceVtable)<<" Rtype="<<hex(u.resourceTypeRva)
               <<" Rmax="<<u.maxInstances<<"/"<<u.maxEntities<<" Ruuid="<<uuidText(u.resourceUuid)
               <<" bodyFlags="<<hex(u.streamFlags)<<" bodyObj="<<hex(u.bodyObject)<<" bodyLoc=\""<<u.bodyLocation<<"\""
               <<" firstActor="<<hex(u.firstActor)<<" firstSetup="<<hex(u.firstActorSetupRva)
               <<" freeActor="<<hex(u.freeActor)<<" freeSetup="<<hex(u.freeActorSetupRva)<<"\n";
            if(u.resource)holdersWanted.push_back({u.resource,std::string(kindName(u.kind))+"Resource"});
        }
        dumpStreamHolders(s,out,holdersWanted);
        out<<stateText(s);
        if(log)log(out.str());
        return true;
    }

    if(c.verb==Verb::AreaState){
        if(log)log(stateText(s));
        return true;
    }

    if(c.verb==Verb::Release){
        return releaseLedger(s,false,api,log);
    }

    if(c.verb==Verb::At){
        const auto snap=readSnapshot(s);
        return spawnOne(s,snap,c.kind,c.at,false,api,log);
    }

    if(c.verb==Verb::AreaDrop){
        if(!area_.active){if(log)log("BTAREA drop: no active btarea\n");return true;}
        bool hasAreaActors=false;
        for(const auto& o:owned_)if(o.fromArea){hasAreaActors=true;break;}
        if(hasAreaActors&&!releaseLedger(s,true,api,log)){
            if(log)log("BTAREA drop refused: owned area actors did not release cleanly; area kept\n");
            return false;
        }
        std::ostringstream out;
        if(weatherPins(s)&&api.rain){
            api.rain(area_.at,area_.radius,RainExpire,ownerKey());
            out<<"BTAREA drop: expired mod rain influence at "<<num(area_.at[0])<<","<<num(area_.at[1])<<","<<num(area_.at[2])<<"\n";
        }
        area_=ActiveArea{};
        if(log)log(out.str());
        return true;
    }

    // Verb::Area
#ifndef MUTANT_BTAREA_ONCE
    if(area_.active){if(log)log("BTAREA refused: a btarea is already active; btarea_drop first\n");return false;}
#endif
    if(!weatherPins(s)){if(log)log("BTAREA refused: weather influence prologues (0x2e14f60 / 0x2e14fa0) differ from build 13300582\n");return false;}
    if(!api.rain){if(log)log("BTAREA refused: no weather adapter\n");return false;}
#ifndef MUTANT_BTAREA_MOVE_GATE
    if(c.move){if(log)log("BTAREA refused: not verified: moving a registered BT area (G+0x328 entry +0x20/+0x22c, a scene the scene manager also places); nothing written\n");return false;}
#endif
    const auto snap=readSnapshot(s);
    if(!snap.weatherState){if(log)log("BTAREA refused: weather state W=*(image+0x7bf83b8) is null\n");return false;}
#ifndef MUTANT_BTAREA_CLEARED
    if(inClearedSphere(snap.clearedSpheres,c.at)){
        if(log)log("BTAREA refused: point lies inside a catcher cleared sphere (weather reads clear there; rain wakes no BTs)\n");
        return false;
    }
#endif
    // Check whether an existing registered BT area already covers (X, Y, Z).
    const BtAreaInfo* covering=nullptr;
    double bestCov=1e30;
    for(const auto& a:snap.areas){
        if(!finite(a.position)||!(a.radius>0.f))continue;
        const double d=dist2D(a.position,c.at);
        if(d<=double(a.radius)&&d<bestCov){bestCov=d;covering=&a;}
    }

    ActiveArea next;
    next.active=true;next.at=c.at;next.radius=c.radius;next.density=c.density;
    next.gazerManager=snap.gazerManager;next.weatherState=snap.weatherState;
    std::ostringstream out;

    if(covering){
        next.area=covering->address;next.areaVtable=covering->vtable;next.areaUuid=covering->uuid;
        out<<"BTAREA point lies inside registered BT area "<<hex(covering->address)<<" (r="<<num(covering->radius)
           <<", active="<<(covering->active?"yes":"no")<<"): no area mutated\n";
    }else{
        out<<"BTAREA no registered BT area covers "<<num(c.at[0])<<","<<num(c.at[1])<<","<<num(c.at[2])
           <<": rain only (a new BT area needs the gazer manager's registration, not known)\n";
    }

    if(!api.rain(c.at,c.radius,RainLifetime,ownerKey())){
        if(log)log("BTAREA refused: rain influence call failed\n");
        return false;
    }
    next.lastRenewMs=nowMs?nowMs:1;
    area_=next;++rainRenewals_;
    out<<"BTAREA rain placed at "<<num(c.at[0])<<","<<num(c.at[1])<<","<<num(c.at[2])<<" r="<<num(c.radius)
       <<" lifetime="<<num(RainLifetime)<<" s (mod owner key, non-saved)\n";
    if(log)log(out.str());

    if(c.density>0){
        const double ring=std::min(double(c.radius)*0.5,25.0);
        constexpr double TwoPi=6.2831853071795864769;
        for(uint32_t i=0;i<c.density;++i){
            const double ang=TwoPi*double(i)/double(c.density);
            Vec3 p{c.at[0]+ring*std::cos(ang),c.at[1]+ring*std::sin(ang),c.at[2]};
            if(!spawnOne(s,readSnapshot(s),Kind::Gazer,p,true,api,log))break;
        }
    }
    return true;
}

void Holder::raiseEntities(const discovery::Sampler& s,const BtUnitInfo& unit,const Api& api,const Log& log){
#ifndef MUTANT_BTAREA_ENTITY_RAISE
    if(!unit.resource||!api.poke)return;
    if(raise_.resource&&raise_.resource!=unit.resource){if(log)log("BTAT gazer R+0x24 not raised: another gazer resource is raised already\n");return;}
    uint32_t now=0;if(!rd(s,unit.resource+game::BtUnitResource::Entities,now))return;
    if(!raise_.resource){raise_.resource=unit.resource;raise_.original=now;}
    else if(now!=raise_.written){if(log)log("BTAT gazer R+0x24 reads "+std::to_string(now)+", not the "+std::to_string(raise_.written)+" written: left as it is\n");return;}
    uint32_t owned=0;for(const auto& o:owned_)if(o.kind==Kind::Gazer&&o.resource==unit.resource)++owned;
    const uint32_t want=raise_.original+owned;
    if(want<=now){raise_.written=now;return;}
    if(!api.poke(unit.resource+game::BtUnitResource::Entities,&want,sizeof want)){if(log)log("BTAT gazer R+0x24 write refused\n");return;}
    raise_.written=want;
    if(log)log("BTAT gazer R+0x24 (MaxEntityCount) "+std::to_string(now)+" -> "+std::to_string(want)+"\n");
#else
    (void)s;(void)unit;(void)api;(void)log;
#endif
}
void Holder::lowerEntities(const discovery::Sampler& s,const Api& api,const Log& log){
    if(!raise_.resource)return;
    for(const auto& o:owned_)if(o.kind==Kind::Gazer&&o.resource==raise_.resource)return;
    uint32_t now=0;
    if(rd(s,raise_.resource+game::BtUnitResource::Entities,now)&&now==raise_.written&&now!=raise_.original&&api.poke
       &&api.poke(raise_.resource+game::BtUnitResource::Entities,&raise_.original,sizeof raise_.original)){
        if(log)log("BTRELEASE gazer R+0x24 put back "+std::to_string(now)+" -> "+std::to_string(raise_.original)+"\n");}
    else if(now!=raise_.written&&log)log("BTRELEASE gazer R+0x24 reads "+std::to_string(now)+", not the "+std::to_string(raise_.written)+" written: left as it is\n");
    raise_=EntityRaise{};
}
bool Holder::place(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,const Vec3& at,float radius,uint32_t density,const Gate& g,const Api& api,const Log& log){
    Command c;c.verb=Verb::Area;c.at=at;c.radius=radius;c.density=density;
    if(!finite(at)||!std::isfinite(radius)||radius<MinRadius||radius>MaxRadius||density>MaxDensity){if(log)log("BTAREA refused: point, radius or density out of range\n");return false;}
    return run(s,porter,nowMs,c,g,api,log);
}
bool Holder::spawn(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,Kind kind,const Vec3& at,const Gate& g,const Api& api,const Log& log){
    Command c;c.verb=Verb::At;c.kind=kind;c.at=at;
    if(!finite(at)){if(log)log("BTAT refused: point out of range\n");return false;}
    return run(s,porter,nowMs,c,g,api,log);
}
bool Holder::releaseAll(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,const Gate& g,const Api& api,const Log& log){
    Command c;c.verb=Verb::Release;return run(s,porter,nowMs,c,g,api,log);
}
bool Holder::drop(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,const Gate& g,const Api& api,const Log& log){
    Command c;c.verb=Verb::AreaDrop;return run(s,porter,nowMs,c,g,api,log);
}

void Holder::tick(const discovery::Sampler& s,uint64_t porter,uint64_t nowMs,const Gate& g,const Api& api,const Log& log){
    if(!g.thread)return;
    if(checkWorld(s,porter,g.loaded,log))return;
    if(!area_.active||!g.loaded)return;
#ifndef MUTANT_BTAREA_RENEW
    if(area_.lastRenewMs&&nowMs>=area_.lastRenewMs&&nowMs-area_.lastRenewMs<RenewMs)return;
#endif
    if(!weatherPins(s)||!api.rain)return;
    uint64_t ws=0;
    if(!rd(s,s.base+WeatherStateSlot,ws)||ws!=area_.weatherState){
        area_=ActiveArea{};
        if(log)log("BTAREA weather state changed: stopping rain renewal\n");
        return;
    }
    if(api.rain(area_.at,area_.radius,RainLifetime,ownerKey())){
        area_.lastRenewMs=nowMs?nowMs:1;++rainRenewals_;
    }
}

#ifdef _WIN32
namespace {
bool guardedWrite(uint64_t at,const void* from,size_t n){
    MEMORY_BASIC_INFORMATION m{};
    if(!at||!from||!n||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT
       ||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))
       ||!(m.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))
       ||at+n>reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize)return false;
    std::memcpy(reinterpret_cast<void*>(at),from,n);
    return true;
}
}
Api nativeApi(discovery::Sampler& s){
    Api a;
    const mod::ImageBase b=s.base;
    auto* sp=&s;
    a.rain=[sp,b](const Vec3& at,float radius,float lifetime,uint64_t owner){
        if(!owner||!weatherPins(*sp)||!finite(at)||!std::isfinite(radius)||!std::isfinite(lifetime))return false;
        uint64_t w=0;if(!rd(*sp,b+WeatherStateSlot,w)||!w)return false;
        alignas(16) double pos[4]={at[0],at[1],at[2],0.0};
        weather::influence(*sp,weather::Mode::Rain,w,pos,radius,lifetime,reinterpret_cast<void*>(owner));
        return true;
    };
    a.poke=[](uint64_t at,const void* from,size_t n){return guardedWrite(at,from,n);};
    a.findActor=[sp,b](uint32_t id){
        if(!actorPins(*sp))return uint64_t(0);
        uint64_t m=0;if(!rd(*sp,b+game::GameActorManager::Slot,m)||!m)return uint64_t(0);
        return reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+game::GameActorManager::ActorById)(m,id);
    };
    a.releaseActor=[sp,b](uint32_t id){
        if(!actorPins(*sp))return false;
        uint64_t m=0;if(!rd(*sp,b+game::GameActorManager::Slot,m)||!m)return false;
        return reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(b+ActorReleaseFn)(m,&id);
    };
    a.insert=[sp,b](uint64_t unit,const Vec3& at,uint64_t config,uint32_t& outId){
        if(!actorPins(*sp)||!unit||!finite(at))return false;
        uint64_t vt=0,slot=0;
        if(!rd(*sp,unit,vt)||!rd(*sp,vt+UnitInsertSlot,slot)||slot!=b+GenericInsertFn)return false;
        alignas(16) std::array<uint8_t,0x100> setup{};
        const uint32_t tag=0x62746174; // "btat"
        std::memcpy(setup.data(),&tag,4);
        std::memcpy(setup.data()+8,at.data(),24);
        const float rot[9]={1,0,0, 0,1,0, 0,0,1};
        std::memcpy(setup.data()+0x20,rot,36);
        std::memcpy(setup.data()+0x58,&config,8);
        return reinterpret_cast<bool(*)(uint64_t,const void*,uint32_t*)>(b+GenericInsertFn)(unit,setup.data(),&outId);
    };
    return a;
}
#endif

std::string handsPins(const discovery::Sampler& s){
    // Xbox: both load the hunter manager from its slot (0x54a3d18, the place of 0x7becbd0) instead of rcx; the same lock
    // +0x128, held crowd +0x158 and give-back message 0x7b6ce2af
    static const codepins::Table request={{"the hunter crowd request",HuntersRequest,{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x80,0x00},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x54,0x41,0x56}}}}};
    static const codepins::Table dismiss={{"the hunter crowd give-back",HuntersDismiss,{0x40,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x63,0x76,0x5a,0x02,0x48,0x33,0xc4},
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x53,0xa6,0xdf,0x01,0x48,0x33,0xc4}}}}};
    if(auto why=codepins::check(s,request);!why.empty())return why;
    return codepins::check(s,dismiss);
}
uint64_t huntersAttached(const discovery::Sampler& s){
    uint64_t H=0,v=0;if(!s.read(s.base+game::HunterManager::Slot,&H,8)||!H||!s.read(H+game::HunterManager::CrowdWeak,&v,8))return 0;return v;
}
uint64_t huntersHeld(const discovery::Sampler& s){
    uint64_t H=0,held=0;if(!s.read(s.base+game::HunterManager::Slot,&H,8)||!H||!s.read(H+HuntersHeld,&held,8))return 0;return held;
}
bool handsAt(const discovery::Sampler& s,const Vec3& at,const Gate& g,const HandsApi& api,const Log& log){
    auto refuse=[&](const std::string& why){if(log)log("HANDS refused: "+why+"; nothing asked\n");return false;};
    if(auto no=refusal(g,Verb::At);!no.empty())return refuse(no);
    for(double v:at)if(!std::isfinite(v)||std::fabs(v)>200000)return refuse("the point is not a finite place");
    if(auto no=handsPins(s);!no.empty())return refuse(no);
    uint64_t H=0;if(!s.read(s.base+game::HunterManager::Slot,&H,8)||!H)return refuse("no hunter manager (*(image+0x7becbd0))");
    if(huntersAttached(s))return refuse("a hunter crowd is attached already (the game's catch): nothing asked");
#ifndef MUTANT_BTAREA_HANDS_ONE
    if(huntersHeld(s))return refuse("a hunter crowd is held already (the game's or ours): handsRelease first");
#endif
    if(!api.request)return refuse("no native adapter");
    api.request(H,at,HuntersRadius,true);
    const uint64_t held=huntersHeld(s);
    if(log)log("HANDS asked at "+std::to_string(at[0])+" "+std::to_string(at[1])+" "+std::to_string(at[2])+": crowd "+hex(held)+"\n");
    if(!held)return false;
#ifndef MUTANT_BTAREA_HANDS_ATTACH
    if(api.weakSet){api.weakSet(H+game::HunterManager::CrowdWeak,held);if(log)log("HANDS crowd attached at H+0x140: "+hex(huntersAttached(s))+"\n");}
#endif
    return true;
}
bool handsRelease(const discovery::Sampler& s,const Gate& g,const HandsApi& api,const Log& log){
    if(auto no=refusal(g,Verb::Release);!no.empty()){if(log)log("HANDS release refused: "+no+"\n");return false;}
    uint64_t H=0;if(!s.read(s.base+game::HunterManager::Slot,&H,8)||!H||!huntersHeld(s))return true;   // nothing held
    if(auto no=handsPins(s);!no.empty()){if(log)log("HANDS release refused: "+no+"\n");return false;}
    if(!api.dismiss)return false;
    if(api.weakSet&&huntersAttached(s)==huntersHeld(s))api.weakSet(H+game::HunterManager::CrowdWeak,0);   // ours: detached first
    api.dismiss(H);
    if(log)log(std::string("HANDS given back: ")+(huntersHeld(s)?"a crowd is still held":"none held")+"\n");
    return !huntersHeld(s);
}
HandsApi nativeHands(const discovery::Sampler& s){
#ifdef _WIN32
    if(auto no=handsPins(s);!no.empty())throw std::runtime_error(no);
    if(!codepins::differs(s,"weak link",WeakLinkFn,WeakLinkBytes.data(),WeakLinkBytes.size()).empty()||!codepins::differs(s,"weak unlink",WeakUnlinkFn,WeakUnlinkBytes.data(),WeakUnlinkBytes.size()).empty())
        throw std::runtime_error("the weak reference link / unlink (0x191c790 / 0x191c810) differ from the pinned image");
    const mod::ImageBase B=s.base;HandsApi a;
    a.weakSet=[B](uint64_t ref,uint64_t target){reinterpret_cast<void(*)(uint64_t)>(B+WeakUnlinkFn)(ref);*reinterpret_cast<uint64_t*>(ref)=target;
        reinterpret_cast<void(*)(uint64_t)>(B+WeakLinkFn)(ref);};
    a.request=[B](uint64_t H,const Vec3& at,float radius,bool flag){alignas(16) double p[4]={at[0],at[1],at[2],0};
        reinterpret_cast<void(*)(uint64_t,const double*,float,bool)>(B+HuntersRequest)(H,p,radius,flag);};
    a.dismiss=[B](uint64_t H){reinterpret_cast<void(*)(uint64_t)>(B+HuntersDismiss)(H);};
    return a;
#else
    (void)s;throw std::runtime_error("the hands need the game (Windows)");
#endif
}
std::optional<Hunter> nearestHunter(const discovery::Sampler& s,const Vec3& porter){
    const auto list=census::Census::take(s,s.base);   // census.h
    if(!list.readable()||list.units().empty())return std::nullopt;
    std::optional<Hunter> best;
    for(const auto& e:list.units()){const uint64_t u=e.address;uint64_t actors=0;uint32_t pool=0;
        if(!u||e.kind!=census::Kind::Gazer||!rd(s,u+game::GameActorUnit::ActorCount,pool)||!rd(s,u+game::GameActorUnit::Actors,actors)||!actors)continue;
        for(uint32_t j=0;j<pool&&j<1024;++j){uint64_t a=0;uint8_t live=0;uint32_t state=0;Vec3 at{};
            if(!rd(s,actors+8*uint64_t(j),a)||!a||!rd(s,a+game::GameActor::Live,live)||!live||!rd(s,a+GazerState,state)||!rd(s,a+game::GameActor::Place,at))continue;
#ifndef MUTANT_BTAREA_HUNT_ANY
            if(state!=GazerHunting)continue;
#endif
            const double d=std::hypot(at[0]-porter[0],at[1]-porter[1]);
            if(d<=HuntReach&&(!best||d<best->distance))best=Hunter{a,d,at};}}
    return best;
}
bool huntNear(const discovery::Sampler& s,const Vec3& porter,const Gate& g,const std::function<void(uint64_t,const void*,size_t)>& poke,const Log& log){
    auto refuse=[&](const std::string& why){if(log)log("HUNTNEAR refused: "+why+"; nothing written\n");return false;};
    if(auto no=refusal(g,Verb::At);!no.empty())return refuse(no);
    for(double v:porter)if(!std::isfinite(v))return refuse("the porter's place is not finite");
    const auto h=nearestHunter(s,porter);
    if(!h)return refuse("no live gazer in its hunting state (+0x24 2) within 300 m: a registered BT area's own gazers hunt in its rain");
    if(!poke)return refuse("no adapter");
    const Vec3 to{porter[0]+HuntGap,porter[1],porter[2]};
    for(uint64_t off:{game::GameActor::Place,GazerPlaceCopy,GazerPlaceCopy2})poke(h->actor+off,to.data(),24);
    if(log)log("HUNTNEAR hunting gazer "+hex(h->actor)+" moved from "+std::to_string(int(h->distance))+" m to 2 m from the porter\n");
    return true;
}
uint64_t registeredAreaAt(const discovery::Sampler& s,const Vec3& at){
    uint64_t G=0,array=0;int32_t n=0;
    if(!rd(s,s.base+game::GazerManager::Slot,G)||!G||!rd(s,G+game::GazerManager::AreaCount,n)||n<=0||n>4096||!rd(s,G+game::GazerManager::Areas,array)||!array)return 0;
    for(int32_t i=0;i<n;++i){uint64_t a=0;Vec3 c{};float r=0;
        if(!rd(s,array+8*uint64_t(i),a)||!a||!rd(s,a+AreaPosition,c)||!rd(s,a+AreaRadius,r)||!(r>0))continue;
#ifndef MUTANT_BTAREA_HANDS_AREA
        if(std::hypot(c[0]-at[0],c[1]-at[1])<=double(r))return a;
#else
        return a;
#endif
    }
    return 0;
}
HandsResult handsByHunter(const discovery::Sampler& s,const Vec3& at,const Gate& g,const std::function<void(uint64_t,const void*,size_t)>& poke,const Log& log){
    HandsResult r;
    if(auto no=refusal(g,Verb::At);!no.empty()){r.why=no;return r;}
    for(double v:at)if(!std::isfinite(v)){r.why="the point is not finite";return r;}
    if(!poke){r.why="no adapter";return r;}
    if(!registeredAreaAt(s,at)){r.call=HandsCall::NoArea;r.why=HandsNoArea;return r;}
    const auto h=nearestHunter(s,at);
    if(!h){r.call=HandsCall::NoHunter;r.why=HandsNoHunter;return r;}
    const Vec3 to{at[0]+HuntGap,at[1],at[2]};
    for(uint64_t off:{game::GameActor::Place,GazerPlaceCopy,GazerPlaceCopy2})poke(h->actor+off,to.data(),24);
    if(log)log("HANDS hunting gazer "+hex(h->actor)+" moved from "+std::to_string(int(h->distance))+" m to 2 m from the point\n");
    r.call=HandsCall::Moved;r.actor=h->actor;return r;
}
bool handsGoing(const discovery::Sampler& s,uint64_t actor){
    if(huntersAttached(s))return true;
    uint8_t live=0;uint32_t state=0;
    return actor&&rd(s,actor+game::GameActor::Live,live)&&live&&rd(s,actor+GazerState,state)&&state==GazerHunting;
}
}
