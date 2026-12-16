// Feature-module hot reload, the resident core (hotload.h, docs/design/hot-reload.md).
#include "hotload.h"
#include "image.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
namespace mod::hotload {
namespace {
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
bool overlaps(uint64_t a,size_t n,uint64_t b,size_t m){return a<b+m&&b<a+n;}
}
uint32_t PatchTable::install(Memory& memory,Owner owner,const std::string& name,uint64_t address,const std::vector<uint8_t>& bytes,
                             const std::vector<uint8_t>* expect,std::string& why) {
    if(bytes.empty()||bytes.size()>MaxBytes){why="patch size "+std::to_string(bytes.size())+" outside 1.."+std::to_string(MaxBytes);return 0;}
    if(patches_.size()>=MaxPatches){why="patch table full";return 0;}
    if(!address||address+bytes.size()<address){why="bad address";return 0;}
#ifndef MUTANT_HOTLOAD_OVERLAP
    for(const auto& p:patches_)if(overlaps(address,bytes.size(),p.address,p.patched.size())){
        why="overlaps patch "+std::to_string(p.id)+" ("+p.name+" at "+hex(p.address)+")";return 0;}
#endif
    std::vector<uint8_t> original(bytes.size());
    if(!memory.read(address,original.data(),original.size())){why="game bytes at "+hex(address)+" unreadable";return 0;}
#ifndef MUTANT_HOTLOAD_EXPECT_IGNORED
    if(expect&&(*expect!=original)){why="game bytes at "+hex(address)+" are not the expected ones";return 0;}
#else
    (void)expect;
#endif
    if(!memory.write(address,bytes.data(),bytes.size())){why="write at "+hex(address)+" failed";return 0;}
    std::vector<uint8_t> back(bytes.size());
    if(!memory.read(address,back.data(),back.size())||back!=bytes){
        memory.write(address,original.data(),original.size());why="patch at "+hex(address)+" did not read back";return 0;}
    Patch p;p.id=next_++;p.owner=owner;p.name=name;p.address=address;p.original=std::move(original);p.patched=bytes;
    patches_.push_back(std::move(p));
    return patches_.back().id;
}
bool PatchTable::remove(Memory& memory,uint32_t id,std::string& why) {
    auto it=std::find_if(patches_.begin(),patches_.end(),[&](const Patch& p){return p.id==id;});
    if(it==patches_.end()){why="no patch "+std::to_string(id);return false;}
    std::vector<uint8_t> now(it->patched.size());
    if(!memory.read(it->address,now.data(),now.size())){why="patch "+std::to_string(id)+" unreadable";return false;}
#ifndef MUTANT_HOTLOAD_RESTORE_BLIND
    if(now!=it->patched){why="patch "+std::to_string(id)+" ("+it->name+" at "+hex(it->address)+") was overwritten since; left in place";return false;}
#endif
    if(!memory.write(it->address,it->original.data(),it->original.size())){why="restore of patch "+std::to_string(id)+" failed";return false;}
    std::vector<uint8_t> back(it->original.size());
    if(!memory.read(it->address,back.data(),back.size())||back!=it->original){why="patch "+std::to_string(id)+" did not read back restored";return false;}
    patches_.erase(it);
    return true;
}
bool PatchTable::forget(uint32_t id) {
    auto it=std::find_if(patches_.begin(),patches_.end(),[&](const Patch& p){return p.id==id;});
    if(it==patches_.end())return false;
    patches_.erase(it);return true;
}
PatchTable::Restore PatchTable::restoreOwner(Memory& memory,Owner owner) {
    Restore r;
#ifdef MUTANT_HOTLOAD_NO_RESTORE
    (void)memory;(void)owner;return r;
#else
    std::vector<uint32_t> ids;
    for(auto it=patches_.rbegin();it!=patches_.rend();++it)if(it->owner==owner)ids.push_back(it->id);
    for(auto id:ids){std::string why;if(remove(memory,id,why))++r.restored;else r.conflicts.push_back(why);}
    return r;
#endif
}
std::vector<std::string> PatchTable::referencesInto(uint64_t base,uint64_t size) const {
    std::vector<std::string> out;
#ifdef MUTANT_HOTLOAD_NO_REFSCAN
    (void)base;(void)size;return out;
#else
    if(!size)return out;
    auto inside=[&](uint64_t v){return v>=base&&v-base<size;};
    for(const auto& p:patches_){
        const auto& b=p.patched;bool hit=false;
        for(size_t i=0;!hit&&i+8<=b.size();++i){uint64_t v;std::memcpy(&v,b.data()+i,8);hit=inside(v);}
        for(size_t i=0;!hit&&i+5<=b.size();++i)if(b[i]==0xE8||b[i]==0xE9){
            int32_t rel;std::memcpy(&rel,b.data()+i+1,4);hit=inside(p.address+i+5+uint64_t(int64_t(rel)));}
        if(hit)out.push_back("patch "+std::to_string(p.id)+" ("+p.name+" at "+hex(p.address)+") reaches into the module");
    }
    return out;
#endif
}
size_t PatchTable::count(Owner owner) const {
    return size_t(std::count_if(patches_.begin(),patches_.end(),[&](const Patch& p){return p.owner==owner;}));
}

bool kindOk(const std::string& k) {
    if(k.empty()||k.size()>HandOver::MaxKind)return false;
    for(char c:k)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return false;
    return true;
}
bool textOk(const std::string& t) {
    if(t.size()>HandOver::MaxText)return false;
    for(char c:t)if(c<0x20||c>0x7e)return false;
    return true;
}
bool HandOver::park(const Entry& e,std::string& why) {
    if(!kindOk(e.kind)){why="bad kind";return false;}
    if(!textOk(e.text)){why="bad text";return false;}
#ifndef MUTANT_HOTLOAD_DATA_UNBOUNDED
    if(e.data.size()>MaxData){why="data above "+std::to_string(MaxData)+" bytes";return false;}
    if(bytes()+e.data.size()>MaxTotal){why="the hand-over's data would pass "+std::to_string(MaxTotal)+" bytes";return false;}
#endif
    if(entries_.size()>=MaxEntries){why="hand-over table full";return false;}
    for(const auto& x:entries_)if(x.kind==e.kind&&x.key==e.key){why="already parked: "+e.kind+" "+std::to_string(e.key);return false;}
    entries_.push_back(e);return true;
}
size_t HandOver::bytes() const {size_t n=0;for(const auto& e:entries_)n+=e.data.size();return n;}
bool HandOver::has(const std::string& kind) const {for(const auto& e:entries_)if(e.kind==kind)return true;return false;}
std::vector<Entry> HandOver::claim(const std::string& kind,uint32_t schema) {
    std::vector<Entry> out,keep;
    for(auto& e:entries_){
#ifdef MUTANT_HOTLOAD_SCHEMA_ANY
        const bool mine=e.kind==kind;(void)schema;
#else
        const bool mine=e.kind==kind&&e.schema==schema;
#endif
        (mine?out:keep).push_back(std::move(e));
    }
    entries_=std::move(keep);
    return out;
}

const char* name(Outcome o) {
    switch(o){
        case Outcome::Loaded:return "loaded";case Outcome::Reloaded:return "reloaded";case Outcome::Unloaded:return "unloaded";
        case Outcome::Refused:return "refused";case Outcome::StageFailed:return "stage-failed";case Outcome::Busy:return "busy";
        case Outcome::DetachRefused:return "detach-refused";case Outcome::RestoreConflict:return "restore-conflict";
        case Outcome::StillReferenced:return "still-referenced";case Outcome::UnloadPinned:return "unload-pinned";
        case Outcome::AttachFailed:return "attach-failed";
    }
    return "?";
}
const char* name(Phase p) {
    switch(p){case Phase::Empty:return "empty";case Phase::Running:return "running";case Phase::Failed:return "failed";}
    return "?";
}
bool Machine::takeOut(Backend& b,PatchTable& patches,Memory& memory,Outcome& failed,std::string& why) {
    if(!b.quiesce()){failed=Outcome::Busy;why="the module is not at a safe point";return false;}
#ifndef MUTANT_HOTLOAD_DETACH_SKIPPED
    if(!b.detach()){failed=Outcome::DetachRefused;why="the module refused to detach";return false;}
#endif
    // From here the old module has let go: it is never called again.
    const auto r=patches.restoreOwner(memory,Owner::Module);
    if(!r.conflicts.empty()){phase_=Phase::Failed;failed=Outcome::RestoreConflict;why=r.conflicts.front();return false;}
    uint64_t base=0,size=0;b.image(base,size);
    const auto refs=patches.referencesInto(base,size);
    if(!refs.empty()){phase_=Phase::Failed;failed=Outcome::StillReferenced;why=refs.front();return false;}
#ifdef MUTANT_HOTLOAD_UNLOAD_UNVERIFIED
    b.unload();
#else
    if(!b.unload()){phase_=Phase::Empty;failed=Outcome::UnloadPinned;why="the old image did not leave the process";return false;}
#endif
    phase_=Phase::Empty;
    return true;
}
Outcome Machine::reload(Backend& b,PatchTable& patches,Memory& memory,const std::string& source,std::string& why) {
#ifndef MUTANT_HOTLOAD_REENTRANT
    if(depth_){why="asked from inside a module call";return Outcome::Refused;}
#endif
    if(phase_==Phase::Failed){why="an earlier module could not be removed: restart the game";return Outcome::Refused;}
    const bool had=phase_==Phase::Running;
    Outcome failed=Outcome::Refused;
#ifdef MUTANT_HOTLOAD_STAGE_AFTER_DETACH
    if(had&&!takeOut(b,patches,memory,failed,why))return failed;
    if(!b.stage(source,why))return Outcome::StageFailed;
#else
    // The candidate is loaded and checked first: a broken build never costs the module that runs.
    if(!b.stage(source,why))return Outcome::StageFailed;
    if(had&&!takeOut(b,patches,memory,failed,why)){b.discard();return failed;}
#endif
    if(!b.attach(why)){
        // The new module may have patched before it failed: put those back before its image goes.
        const auto r=patches.restoreOwner(memory,Owner::Module);
        if(!r.conflicts.empty()){phase_=Phase::Failed;why+="; "+r.conflicts.front();return Outcome::RestoreConflict;}   // its image stays loaded
        b.discard();phase_=Phase::Empty;return Outcome::AttachFailed;
    }
    phase_=Phase::Running;++generation_;
    return had?Outcome::Reloaded:Outcome::Loaded;
}
Outcome Machine::unload(Backend& b,PatchTable& patches,Memory& memory,std::string& why) {
    if(depth_){why="asked from inside a module call";return Outcome::Refused;}
    if(phase_!=Phase::Running){why=std::string("no module to unload (")+name(phase_)+")";return Outcome::Refused;}
    Outcome failed=Outcome::Refused;
    if(!takeOut(b,patches,memory,failed,why))return failed;
    return Outcome::Unloaded;
}
}
