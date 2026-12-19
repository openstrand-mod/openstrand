#include "ziplines.h"
#include <array>
#include "image.h"
#include "codepins.h"
#include "own_strand.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::ziplines {
bool standing(const Zip& z){
#ifndef MUTANT_ZIPLINES_STANDING
    if(z.state!=1&&z.state!=2&&z.state!=4)return false; // built, realized or being realized only
#endif
    return !z.removing;
}
std::vector<Zip> read(const discovery::Sampler& s,mod::ImageBase base,uint64_t imageSize){
    std::vector<Zip> out;
    own_strand::Select only;only.record=[](const structures::Record& r){return r.type>=FirstType&&r.type<=LastType;};
    for(auto& x:own_strand::readStructures(s,base,imageSize,only)){
        Zip z;z.object=x.record.object;z.record=z.object+0x18;z.id=x.record.id;z.type=x.record.type;z.state=x.record.state;
        z.level=x.record.level;z.at=x.record.at.position;z.owner=x.owner;z.creator=x.creator;z.online=x.online;
        // Marked for removal: object +0xaa bit 0x40 or +0xab bit 0 (own_strand.h).
        z.removing=(x.flags[2]&0x40)||(x.flags[3]&1);
        // Only a zipline: both class pointers are the zipline's (a pool slot is reused for any kind).
        uint64_t classes[2]{};
        if(!s.read(z.object,&classes[0],8)||!s.read(z.record,&classes[1],8))continue;
#ifndef MUTANT_ZIPLINES_CLASS
        if(classes[0]!=base+ObjectClass||classes[1]!=base+RecordClass)continue;
#endif
        uint64_t config=0;float reach=0;
        if(!s.read(z.object+WorldWord,&z.world,2)||!s.read(z.object+ConfigPointer,&config,8))continue;
        if(config&&s.read(config+Reach,&reach,4)&&std::isfinite(reach)&&reach>=MinReach&&reach<=MaxReach)z.reach=reach;
        unsigned char head[16];int32_t count=0,capacity=0;uint64_t entries=0;
        if(s.read(z.object+Links,head,sizeof head)){
            std::memcpy(&count,head,4);std::memcpy(&capacity,head+4,4);std::memcpy(&entries,head+8,8);
#ifndef MUTANT_ZIPLINES_COUNT
            const bool sane=count>=0&&capacity>=count&&unsigned(count)<=MaxLinks&&(count==0||entries);
#else
            const bool sane=count>=0&&(count==0||entries);
#endif
            if(sane){
                std::vector<unsigned char> raw(size_t(count)*LinkBytes);
                if(count==0||s.read(entries,raw.data(),raw.size())){
                    z.linksRead=true;
                    for(int i=0;i<count;++i){uint64_t t;std::memcpy(&t,raw.data()+size_t(i)*LinkBytes,8);if(t)z.links.push_back(t);}}}}
        out.push_back(std::move(z));
    }
    return out;
}
static double distance(const Zip& a,const Zip& b){
    double d=0;for(int i=0;i<3;++i){const double k=a.at[size_t(i)]-b.at[size_t(i)];d+=k*k;}return std::sqrt(d);
}
static bool placed(const Zip& z){
#ifndef MUTANT_ZIPLINES_POSITION
    for(auto x:z.at)if(!std::isfinite(x))return false;
#endif
    return std::isfinite(z.reach)&&z.reach>=MinReach&&z.reach<=MaxReach;
}
Check check(const std::vector<Zip>& all){
    Check c;std::map<uint64_t,const Zip*> byRecord;
    for(auto& z:all){byRecord[z.record]=&z;++c.ziplines;if(z.owner==own_strand::Player)++c.own;else if(z.owner==own_strand::Net)++c.others;}
    auto has=[](const Zip& a,uint64_t r){return std::find(a.links.begin(),a.links.end(),r)!=a.links.end();};
    // Links as pairs, either way; across players: the two ends are not one builder's.
    std::set<std::pair<uint64_t,uint64_t>> pairs;
    for(auto& z:all)for(auto t:z.links)if(byRecord.count(t))pairs.insert({std::min(z.record,t),std::max(z.record,t)});
    c.links=pairs.size();
    for(auto& p:pairs){const Zip& a=*byRecord[p.first];const Zip& b=*byRecord[p.second];
        if(a.owner!=b.owner||(a.owner==own_strand::Net&&a.creator!=b.creator))++c.across;}
    for(size_t i=0;i<all.size();++i){
        const Zip& a=all[i];if(!standing(a)||!placed(a))continue;
        for(size_t j=i+1;j<all.size();++j){
            const Zip& b=all[j];if(!standing(b)||!placed(b))continue;
#ifndef MUTANT_ZIPLINES_WORLD
            if(a.world!=b.world)continue;
#endif
#ifndef MUTANT_ZIPLINES_RANGE
            const float reach=std::min(a.reach,b.reach);
#else
            const float reach=std::max(a.reach,b.reach);
#endif
            if(distance(a,b)>=reach)continue;
            if(a.linksRead&&!has(a,b.record))c.missing.push_back({a.record,b.record});
            if(b.linksRead&&!has(b,a.record))c.missing.push_back({b.record,a.record});}}
    // A link to a zipline that does not stand (one this table no longer holds is the game's: its handle goes null).
    for(auto& a:all){
        if(!standing(a))continue;
        std::set<uint64_t> once;
        for(auto t:a.links){auto f=byRecord.find(t);if(f==byRecord.end()||!once.insert(t).second)continue;
            if(!standing(*f->second))c.ghosts.push_back({a.record,t});}}
    return c;
}
std::string line(const Check& c){
    std::ostringstream o;
    o<<"ZIPLINES "<<c.ziplines<<" here ("<<c.own<<" this player's, "<<c.others<<" other players'), "<<c.links<<" links ("<<c.across
     <<" between players), "<<c.missing.size()<<" missing, "<<c.ghosts.size()<<" to ziplines not standing\n";
    return o.str();
}
std::vector<std::string> dump(const std::vector<Zip>& all){
    std::map<uint64_t,const Zip*> by;for(auto& z:all)by[z.record]=&z;
    auto name=[](const Zip& z){return z.online.empty()?std::to_string(z.id):z.online;};
    std::vector<std::string> out;
    for(auto& z:all){std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"ZIPLINE "<<name(z)<<" id "<<z.id<<" owner "<<int(z.owner)<<" level "<<z.level<<" state "<<int(z.state)<<(z.removing?" removing":"")
         <<" world "<<z.world<<" at "<<z.at[0]<<","<<z.at[1]<<","<<z.at[2]<<" reach "<<z.reach<<" links"<<(z.linksRead?":":" unread");
        for(auto t:z.links){auto f=by.find(t);o<<" "<<(f==by.end()?std::string("?"):name(*f->second));}
        o<<"\n";out.push_back(o.str());}
    return out;
}
void Keeper::plan(std::map<Pair,unsigned>& seen,const std::vector<Pair>& now,std::vector<Pair>& out,Step& s,size_t& budget){
    std::map<Pair,unsigned> next;
    for(auto& p:now){
        if(givenUp_.count(p))continue;
#ifndef MUTANT_ZIPLINES_HASTY
        const unsigned looks=seen.count(p)?seen[p]+1:1;
#else
        const unsigned looks=Looks;
#endif
        next[p]=looks;
        if(looks<Looks)continue;
#ifndef MUTANT_ZIPLINES_CAP
        if(!budget)continue;
#endif
        if(tries_[p]>=TriesPerPair){givenUp_.insert(p);s.givenUp.push_back(p);next.erase(p);continue;}
        ++tries_[p];if(budget)--budget;out.push_back(p);next[p]=0;   // asked: two more looks before it is asked again
    }
    seen=std::move(next);
}
Step Keeper::step(const std::vector<Zip>& all,const Check& c){
    Step s;size_t budget=RepairsPerStep;
    // A pair that is no longer found is forgotten (its tries too): repaired, or the game did it itself.
    for(auto it=tries_.begin();it!=tries_.end();){
        const bool found=std::find(c.missing.begin(),c.missing.end(),it->first)!=c.missing.end()||std::find(c.ghosts.begin(),c.ghosts.end(),it->first)!=c.ghosts.end();
        if(found)++it;else{givenUp_.erase(it->first);it=tries_.erase(it);}}
    plan(ghosts_,c.ghosts,s.unlink,s,budget);
    plan(missing_,c.missing,s.link,s,budget);
    for(auto& z:all){
#ifndef MUTANT_ZIPLINES_LEVEL_ANY
        if(z.owner!=own_strand::Player)continue;     // the builder speaks for a zipline's level; a copy is raised by it
#endif
        if(z.online.empty()||z.level<2||!standing(z))continue;
#ifndef MUTANT_ZIPLINES_LEVEL_VALUE
        if(z.level>3)continue;
#endif
        auto& said=said_[z.online];
#ifndef MUTANT_ZIPLINES_LEVEL_TWICE
        if(z.level<=said)continue;
#endif
        said=z.level;s.say.push_back({z.online,z.level});}
    return s;
}
const std::vector<std::array<uint64_t,2>>& linkCalls(const std::string& build){
    static const std::vector<std::array<uint64_t,2>> pinnedCalls={{LinkTakeCall,WeakTake},{LinkAppendCall,ListAppend},{LinkDropCall,WeakDrop},{UnlinkDropCall,WeakDrop},{UnlinkMoveCall,ListMove}};
    static const std::vector<std::array<uint64_t,2>> xboxCalls={{LinkAppendCall,ListAppend},{LinkDropCall,WeakDrop},{UnlinkDropCall,WeakDrop},{UnlinkMoveCall,WeakTake}};
#ifndef MUTANT_ZIPLINES_XBOX_PINNED_CALLS
    if(build=="xbox")return xboxCalls;
#endif
    return pinnedCalls;
}
Api nativeApi(const discovery::Sampler& s){
#ifdef _WIN32
    static const codepins::Table code={
        {"weak handle link",0x191c790,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74}},   // a weak handle takes its target
        {"weak handle unlink",0x191c810,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f}},   // and lets it go
        {"list append",0x1b54bd0,{0x48,0x89,0x54,0x24,0x10,0x41,0x57,0x48,0x83,0xec,0x40,0x4c,0x8b,0xf9,0x4c,0x89},   // the list's append
         {{"xbox",{0x48,0x89,0x54,0x24,0x10,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x38}}}},
        {"list move",0x1b3e9d0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41}}};  // and its move
    static codepins::Once checked;checked.require(s,code,"zipline link routine differs");
    // The same routines are the ones the zipline's own link (0x2ce5520) and unlink (0x2ce57f0) call (linkCalls).
    const auto& calls=linkCalls(codepins::buildName(s));
    for(auto& c:calls)if(!codepins::direct(s,"zipline link call",c[0],0xe8,c[1]).empty())throw std::runtime_error("zipline link call differs");
    uint64_t slots[3]{};
    if(!s.read(s.base+ObjectClass,slots,sizeof slots)||slots[2]!=s.base+0x2ce5520)throw std::runtime_error("zipline class differs");
    struct Weak { uint64_t target,prev,next; };
    auto take=reinterpret_cast<void(*)(Weak*)>(s.base+WeakTake);
    auto drop=reinterpret_cast<void(*)(Weak*)>(s.base+WeakDrop);
    auto append=reinterpret_cast<void(*)(void*,Weak*)>(s.base+ListAppend);
    auto move=reinterpret_cast<void(*)(Weak*,Weak*,int32_t)>(s.base+ListMove);
    const mod::ImageBase base=s.base;
    // Both ends are ziplines (their two class pointers), and the list is the shape the game keeps.
    auto zipline=[base](uint64_t record){
        if(!record||record<0x10000)return false;
        auto* p=reinterpret_cast<const uint64_t*>(record);return p[0]==base+RecordClass&&*reinterpret_cast<const uint64_t*>(record-0x18)==base+ObjectClass;};
    struct List { int32_t count,capacity; Weak* entries; };
    auto listOf=[](uint64_t record){return reinterpret_cast<List*>(record-0x18+Links);};
    auto sane=[](const List* l){return l->count>=0&&l->capacity>=l->count&&unsigned(l->count)<=MaxLinks&&(l->count==0||l->entries);};
    Api a;
    a.link=[=](uint64_t from,uint64_t to){
        if(from==to||!zipline(from)||!zipline(to))return false;
        auto* l=listOf(from);if(!sane(l))return false;
        for(int32_t i=0;i<l->count;++i)if(l->entries[i].target==to)return false;
        Weak h{to,0,0};take(&h);append(l,&h);drop(&h);   // as 0x2ce55e3..0x2ce5615 does for each zipline in reach
        return true;};
    a.unlink=[=](uint64_t from,uint64_t to){
        if(!zipline(from))return false;
        auto* l=listOf(from);if(!sane(l))return false;
        for(int32_t i=0;i<l->count;++i)if(l->entries[i].target==to){
            // As 0x2ce58b8..0x2ce5900: the entry lets go, the last one moves into its place, the count drops.
            drop(&l->entries[i]);if(i!=l->count-1)move(&l->entries[i],&l->entries[l->count-1],1);--l->count;return true;}
        return false;};
    return a;
#else
    (void)s;throw std::runtime_error("zipline links: Windows only");
#endif
}
}
