// Feature-module hot reload, the resident host (hotload_host.h, docs/design/hot-reload.md).
#include "hotload_host.h"
#include "hotload_name.h"
#include "codepatch.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>
#include <sstream>
#include <system_error>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <link.h>
#endif
namespace fs=std::filesystem;
namespace mod::hotload {
namespace {
#ifdef _WIN32
class WinLoader final : public Loader {
public:
    bool copy(const fs::path& from,const fs::path& to,std::string& why) override {
        if(CopyFileW(from.wstring().c_str(),to.wstring().c_str(),TRUE))return true;
        why="copy to "+to.filename().string()+" failed (error "+std::to_string(GetLastError())+")";return false;
    }
    bool remove(const fs::path& p) override {return DeleteFileW(p.wstring().c_str())!=0;}
    std::vector<std::string> list(const fs::path& folder) override {
        std::vector<std::string> out;std::error_code e;
        for(fs::directory_iterator it(folder,e),end;!e&&it!=end;it.increment(e))out.push_back(it->path().filename().string());
        return out;
    }
    bool load(const fs::path& p,Image& out,std::string& why) override {
        // Dependencies from the module's folder and System32 only, like the proxy loads mod.dll.
        HMODULE m=LoadLibraryExW(p.wstring().c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!m){why="LoadLibrary failed (error "+std::to_string(GetLastError())+")";return false;}
        auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const uint8_t*>(m)+dos->e_lfanew);
        out.handle=m;out.base=reinterpret_cast<uint64_t>(m);out.size=nt->OptionalHeader.SizeOfImage;out.path=p;
        return true;
    }
    void* symbol(const Image& i,const char* name) override {
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(i.handle),name));
    }
    bool unload(Image& i) override {
        if(!i.handle)return true;
        FreeLibrary(static_cast<HMODULE>(i.handle));
        HMODULE still=nullptr;
        const bool mapped=GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                             reinterpret_cast<LPCWSTR>(i.base),&still)&&reinterpret_cast<uint64_t>(still)==i.base;
        if(mapped)return false;
        i=Image{};return true;
    }
};
// The module's patches are written by the mod's one code writer (codepatch.h); reads go through the host's guarded read.
class WinMemory final : public Memory {
public:
    explicit WinMemory(std::function<bool(uint64_t,void*,size_t)> r):read_(std::move(r)){}
    bool read(uint64_t a,void* out,size_t n) override {return read_&&read_(a,out,n);}
    bool write(uint64_t a,const void* in,size_t n) override {return codepatch::process().write(a,in,n);}
private:
    std::function<bool(uint64_t,void*,size_t)> read_;
};
#else
class PosixLoader final : public Loader {
public:
    bool copy(const fs::path& from,const fs::path& to,std::string& why) override {
        std::error_code e;
        if(fs::exists(to,e)){why=to.filename().string()+" exists";return false;}
        if(!fs::copy_file(from,to,fs::copy_options::none,e)){why="copy to "+to.filename().string()+" failed: "+e.message();return false;}
        return true;
    }
    bool remove(const fs::path& p) override {std::error_code e;return fs::remove(p,e);}
    std::vector<std::string> list(const fs::path& folder) override {
        std::vector<std::string> out;std::error_code e;
        for(fs::directory_iterator it(folder,e),end;!e&&it!=end;it.increment(e))out.push_back(it->path().filename().string());
        return out;
    }
    bool load(const fs::path& p,Image& out,std::string& why) override {
        void* h=dlopen(p.c_str(),RTLD_NOW|RTLD_LOCAL);
        if(!h){const char* e=dlerror();why=std::string("dlopen failed: ")+(e?e:"?");return false;}
        struct link_map* map=nullptr;
        if(dlinfo(h,RTLD_DI_LINKMAP,&map)!=0||!map){dlclose(h);why="no link map";return false;}
        struct Range {uint64_t addr=0,lo=~0ull,hi=0;} r;r.addr=map->l_addr;
        dl_iterate_phdr([](struct dl_phdr_info* info,size_t,void* data){
            auto* r=static_cast<Range*>(data);if(info->dlpi_addr!=r->addr)return 0;
            for(int i=0;i<info->dlpi_phnum;++i)if(info->dlpi_phdr[i].p_type==PT_LOAD){
                const uint64_t a=info->dlpi_addr+info->dlpi_phdr[i].p_vaddr;
                if(a<r->lo){r->lo=a;}
                if(a+info->dlpi_phdr[i].p_memsz>r->hi){r->hi=a+info->dlpi_phdr[i].p_memsz;}}
            return 1;},&r);
        if(r.hi<=r.lo){dlclose(h);why="image range unknown";return false;}
        out.handle=h;out.base=r.lo;out.size=r.hi-r.lo;out.path=p;
        return true;
    }
    void* symbol(const Image& i,const char* name) override {return dlsym(i.handle,name);}
    bool unload(Image& i) override {
        if(!i.handle)return true;
        dlclose(i.handle);
        if(void* still=dlopen(i.path.c_str(),RTLD_NOW|RTLD_NOLOAD)){dlclose(still);return false;}
        i=Image{};return true;
    }
};
class PlainMemory final : public Memory {
public:
    explicit PlainMemory(std::function<bool(uint64_t,void*,size_t)> r):read_(std::move(r)){}
    bool read(uint64_t a,void* out,size_t n) override {return read_&&read_(a,out,n);}
    bool write(uint64_t a,const void* in,size_t n) override {std::memcpy(reinterpret_cast<void*>(a),in,n);return true;}
private:
    std::function<bool(uint64_t,void*,size_t)> read_;
};
#endif
uint64_t steadyMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
}
std::unique_ptr<Loader> nativeLoader() {
#ifdef _WIN32
    return std::make_unique<WinLoader>();
#else
    return std::make_unique<PosixLoader>();
#endif
}
std::unique_ptr<Memory> processMemory(std::function<bool(uint64_t,void*,size_t)> read) {
#ifdef _WIN32
    return std::make_unique<WinMemory>(std::move(read));
#else
    return std::make_unique<PlainMemory>(std::move(read));
#endif
}
std::string unstamped(const std::string& line,const std::string& stamp) {
    std::istringstream in(line);std::vector<std::string> words;std::string w;
    while(in>>w)words.push_back(w);
    if(words.size()<2||words.back()!=stamp)return "";
    words.pop_back();
    std::string out;for(const auto& x:words){if(!out.empty())out+=' ';out+=x;}
    return out;
}

Host::Host(Loader& l,Memory& m,Services s,fs::path folder,std::string stamp)
    :loader_(l),memory_(m),services_(std::move(s)),folder_(std::move(folder)),stamp_(std::move(stamp)) {
    api_.size=sizeof api_;api_.abi=MODFEAT_ABI;api_.ctx=this;
#ifndef MUTANT_HOTLOAD_ZERO_BASE
    api_.image_base=services_.imageBase.address();   // the real load address on every build: the module maps its RVAs itself (modfeat.cpp)
#else
    api_.image_base=services_.imageBase.map()?0:services_.imageBase.address();
#endif
#ifndef MUTANT_HOTLOAD_BUILD_STEAM
    const auto* map=services_.imageBase.map();
    buildName_=map&&map->name?map->name:"steam";
#else
    buildName_="steam";
#endif
    api_.build=buildName_.c_str();
    api_.log=&cLog;api_.post=&cPost;api_.read=&cRead;api_.write=&cWrite;api_.patch=&cPatch;api_.unpatch=&cUnpatch;
    api_.park=&cPark;api_.claim=&cClaim;api_.now_ms=&cNow;
    api_.park_data=&cParkData;api_.claim_data=&cClaimData;
    services_api_.size=sizeof services_api_;services_api_.version=MODFEAT_SERVICES_VERSION;
    services_api_.world=&cWorld;services_api_.spawner_has=&cSpawnerHas;services_api_.spawner=&cSpawner;
    services_api_.weapon_slots=&cWeaponSlots;services_api_.slots_text=&cSlotsText;services_api_.boss=&cBoss;
    api_.services=&services_api_;
}
// Process lifetime: a loaded module stays (the game may be running its patched code); only an unused candidate goes.
Host::~Host() {if(staged_)discard();}
void Host::say(const std::string& line) {if(services_.log)services_.log(line.back()=='\n'?line:line+"\n");}
bool Host::command(const std::string& verbArgs) {
    std::istringstream in(verbArgs);std::string verb,arg,extra;in>>verb;
    if(verb=="reload"){
        in>>arg;
        if(in>>extra){say("FEAT reload failed: refused: usage `reload [NAME]`");last_=Outcome::Refused;return true;}
        const std::string source=arg.empty()?DefaultSource:arg;
        change([this,&source]{reload(source);});return true;
    }
    if(verb=="featunload"){change([this]{unloadModule();});return true;}
    if(verb=="featstatus"){say("FEAT status "+status());return true;}
    if(!loaded_||!current_.command||verb.empty())return false;
    int r=0;
    {Call c(machine_);r=current_.command(verbArgs.c_str());}
    if(r<0)say("FEAT "+current_.name+" failed: "+verbArgs);
    return r!=0;
}
// The resident's hooks around a change of module (they lend and take back; a hook that throws is the resident's failure,
// logged, and the change still runs: the hand-over then simply holds nothing of it).
void Host::change(const std::function<void()>& what) {
    if(services_.beforeChange){try{services_.beforeChange();}catch(const std::exception& e){say(std::string("FEAT lend failed: ")+e.what());}}
    what();
#ifndef MUTANT_HOTLOAD_NO_TAKEBACK
    if(services_.afterChange){try{services_.afterChange();}catch(const std::exception& e){say(std::string("FEAT take-back failed: ")+e.what());}}
#endif
}
int Host::call(const std::string& service,const std::string& in,std::string& out) {
    out.clear();
    if(!loaded_||!current_.call||machine_.depth())return 0;
    const void* o=nullptr;uint64_t n=0;int r=0;
    {Call c(machine_);r=current_.call(service.c_str(),in.data(),in.size(),&o,&n);}
    if(r!=0&&o&&n)out.assign(static_cast<const char*>(o),size_t(n));
    return r<0?-1:r>0?1:0;
}
void Host::tick(uint64_t nowMs) {
    if(!loaded_||!current_.tick)return;
    Call c(machine_);current_.tick(nowMs);
}
std::string Host::status() const {
    std::ostringstream o;
    o<<"phase "<<name(machine_.phase())<<" generation "<<machine_.generation();
    if(loaded_)o<<" module "<<current_.name<<" build "<<current_.build<<" file "<<current_.image.path.filename().string();
    o<<" patches "<<patches_.count(Owner::Module)<<" handover "<<handOver_.size()<<" last "<<name(last_);
    return o.str();
}
void Host::reload(const std::string& source) {
    const auto t0=steadyMs();std::string why;
    parked_=0;
    const size_t patchesBefore=patches_.count(Owner::Module);
    last_=machine_.reload(*this,patches_,memory_,source,why);
    const auto ms=steadyMs()-t0;
    if(last_==Outcome::Loaded||last_==Outcome::Reloaded){
        std::ostringstream o;
        o<<"FEAT "<<name(last_)<<" generation "<<machine_.generation()<<" "<<current_.image.path.filename().string()
         <<" ("<<current_.name<<" build "<<current_.build<<") in "<<ms<<" ms; patches put back "<<(last_==Outcome::Reloaded?patchesBefore:0)
         <<", parked "<<parked_<<", left unclaimed "<<handOver_.size();
        say(o.str());
        for(const auto& e:handOver_.left())say("FEAT unclaimed "+e.kind+" schema "+std::to_string(e.schema)+" key "+std::to_string(e.key)+" "+e.text);
        sweep();
    } else {
        say(std::string("FEAT reload failed: ")+name(last_)+": "+why+" (phase "+name(machine_.phase())+")");
        if(machine_.phase()==Phase::Empty&&!loaded_)sweep();
    }
}
void Host::unloadModule() {
    std::string why;parked_=0;
    const size_t before=patches_.count(Owner::Module);
    last_=machine_.unload(*this,patches_,memory_,why);
    if(last_==Outcome::Unloaded){
        say("FEAT unloaded; patches put back "+std::to_string(before)+", parked "+std::to_string(parked_));
        sweep();
    } else say(std::string("FEAT unload failed: ")+name(last_)+": "+why+" (phase "+name(machine_.phase())+")");
}
// Staged copies not loaded any more (this process's older generations, earlier processes' copies) are deleted. One
// that cannot be deleted (still mapped somewhere) is left for a later sweep.
void Host::sweep() {
#ifndef MUTANT_HOTLOAD_KEEP_STAGED
    const std::string keep=loaded_?current_.image.path.filename().string():"";
    for(const auto& n:staleStaged(loader_.list(folder_),keep))loader_.remove(folder_/n);
#endif
}
bool Host::stage(const std::string& source,std::string& why) {
    if(staged_)discard();
    if(!sourceName(source)){why="`"+source+"` is not a feature module's file name (modfeat*.dll in the mod folder)";return false;}
    const auto from=folder_/source;std::error_code e;
    if(!fs::is_regular_file(from,e)){why="no "+source+" in the mod folder";return false;}
    const auto to=folder_/stagedName(stamp_,++loads_);
    if(fs::exists(to,e)&&!loader_.remove(to)){why=to.filename().string()+" exists and cannot be replaced";return false;}
    if(!loader_.copy(from,to,why))return false;
    Module m;
    if(!loader_.load(to,m.image,why)){loader_.remove(to);return false;}
    auto fail=[&](const std::string& w){why=w;loader_.unload(m.image);loader_.remove(to);return false;};
    m.describe=reinterpret_cast<modfeat_describe_fn>(loader_.symbol(m.image,"modfeat_describe"));
    m.attach=reinterpret_cast<modfeat_attach_fn>(loader_.symbol(m.image,"modfeat_attach"));
    m.command=reinterpret_cast<modfeat_command_fn>(loader_.symbol(m.image,"modfeat_command"));
    m.tick=reinterpret_cast<modfeat_tick_fn>(loader_.symbol(m.image,"modfeat_tick"));
    m.quiesce=reinterpret_cast<modfeat_quiesce_fn>(loader_.symbol(m.image,"modfeat_quiesce"));
    m.detach=reinterpret_cast<modfeat_detach_fn>(loader_.symbol(m.image,"modfeat_detach"));
    m.call=reinterpret_cast<modfeat_call_fn>(loader_.symbol(m.image,"modfeat_call"));
    if(!m.describe||!m.attach||!m.command||!m.tick||!m.quiesce||!m.detach||!m.call)return fail(source+" lacks a modfeat_* export");
    const modfeat_info* info=nullptr;
    {Call c(machine_);info=m.describe();}
    if(!info||info->size!=sizeof(modfeat_info)||info->abi!=MODFEAT_ABI)
        return fail(source+" has another ABI (module "+std::to_string(info?info->abi:0)+", resident "+std::to_string(MODFEAT_ABI)+")");
    m.name=info->name&&textOk(info->name)&&*info->name?info->name:"module";
    m.build=info->build&&textOk(info->build)?info->build:"";
    candidate_=std::move(m);staged_=true;
    return true;
}
void Host::discard() {
    if(!staged_)return;
    const auto path=candidate_.image.path;
    loader_.unload(candidate_.image);loader_.remove(path);
    candidate_=Module{};staged_=false;
}
bool Host::quiesce() {
    if(!loaded_)return true;
    Call c(machine_);return current_.quiesce()==1;
}
bool Host::detach() {
    if(!loaded_)return true;
    const size_t before=handOver_.size();int r=0;
    {Call c(machine_);r=current_.detach();}
    parked_=handOver_.size()-before;
    if(r!=1)return false;
    // The module has let go: it is never called again, whatever follows.
    current_.command=nullptr;current_.tick=nullptr;current_.call=nullptr;
    return true;
}
void Host::image(uint64_t& base,uint64_t& size) const {base=loaded_?current_.image.base:0;size=loaded_?current_.image.size:0;}
bool Host::unload() {
    if(!loaded_)return true;
    const auto path=current_.image.path;
    loaded_=false;
    if(!loader_.unload(current_.image)){current_=Module{};return false;}
    current_=Module{};loader_.remove(path);
    return true;
}
bool Host::attach(std::string& why) {
    if(!staged_){why="nothing staged";return false;}
    api_.generation=machine_.generation()+1;
    int r=0;
    {Call c(machine_);r=candidate_.attach(&api_);}
    if(r!=1){why=candidate_.name+" refused to attach";return false;}
    current_=std::move(candidate_);candidate_=Module{};staged_=false;loaded_=true;build_=current_.build;
    return true;
}

void Host::cLog(void* c,const char* line) {if(line)static_cast<Host*>(c)->say(line);}
int Host::cPost(void* c,const char* file,const char* verbArgs) {
    auto* h=static_cast<Host*>(c);
    if(!file||!verbArgs||!h->services_.post)return 0;
    return h->services_.post(file,verbArgs)?1:0;
}
int Host::cRead(void* c,uint64_t a,void* out,uint64_t n) {
    auto* h=static_cast<Host*>(c);
    return out&&n&&n<=(1u<<20)&&h->services_.read&&h->services_.read(a,out,size_t(n))?1:0;
}
int Host::cWrite(void* c,uint64_t a,const void* in,uint64_t n) {
    auto* h=static_cast<Host*>(c);
    return in&&n&&n<=(1u<<20)&&h->services_.write&&h->services_.write(a,in,size_t(n))?1:0;
}
uint32_t Host::cPatch(void* c,const char* name,uint64_t a,const uint8_t* bytes,uint32_t n,const uint8_t* expect) {
    auto* h=static_cast<Host*>(c);
    if(!bytes||!n||n>PatchTable::MaxBytes){h->say("FEAT patch refused: size");return 0;}
    const std::string label=name&&textOk(name)?name:"patch";
    std::vector<uint8_t> b(bytes,bytes+n),x;if(expect)x.assign(expect,expect+n);
    std::string why;
    const auto id=h->patches_.install(h->memory_,Owner::Module,label,a,b,expect?&x:nullptr,why);
    if(!id)h->say("FEAT patch "+label+" refused: "+why);
    return id;
}
int Host::cUnpatch(void* c,uint32_t id) {
    auto* h=static_cast<Host*>(c);std::string why;
    for(const auto& p:h->patches_.all())if(p.id==id&&p.owner!=Owner::Module){h->say("FEAT unpatch refused: not the module's");return 0;}
    if(h->patches_.remove(h->memory_,id,why))return 1;
    h->say("FEAT unpatch "+std::to_string(id)+" refused: "+why);return 0;
}
int Host::cPark(void* c,const char* kind,uint32_t schema,uint64_t key,const uint64_t* words,const char* text) {
    auto* h=static_cast<Host*>(c);
    if(!kind)return 0;
    Entry e;e.kind=kind;e.schema=schema;e.key=key;if(words)for(int i=0;i<4;++i)e.words[size_t(i)]=words[i];e.text=text?text:"";
    std::string why;
    if(h->handOver_.park(e,why))return 1;
    h->say("FEAT park refused: "+why);return 0;
}
uint32_t Host::cClaim(void* c,const char* kind,uint32_t schema,void (*each)(void*,uint64_t,const uint64_t*,const char*),void* user) {
    auto* h=static_cast<Host*>(c);
    if(!kind||!each)return 0;
    const auto got=h->handOver_.claim(kind,schema);
    for(const auto& e:got)each(user,e.key,e.words.data(),e.text.c_str());
    return uint32_t(got.size());
}
int Host::cParkData(void* c,const char* kind,uint32_t schema,uint64_t key,const void* data,uint64_t n) {
    auto* h=static_cast<Host*>(c);
    if(!kind||(n&&!data)||n>HandOver::MaxData)return 0;
    Entry e;e.kind=kind;e.schema=schema;e.key=key;if(n)e.data.assign(static_cast<const char*>(data),size_t(n));
    std::string why;
    if(h->handOver_.park(e,why))return 1;
    h->say("FEAT park refused: "+why);return 0;
}
uint32_t Host::cClaimData(void* c,const char* kind,uint32_t schema,void (*each)(void*,uint64_t,const void*,uint64_t),void* user) {
    auto* h=static_cast<Host*>(c);
    if(!kind||!each)return 0;
    const auto got=h->handOver_.claim(kind,schema);
    for(const auto& e:got)each(user,e.key,e.data.data(),e.data.size());
    return uint32_t(got.size());
}
int Host::cWorld(void* c,modfeat_world* out) {
    auto* h=static_cast<Host*>(c);
    if(!out||out->size!=sizeof(modfeat_world)||!h->services_.world)return 0;
    try{modfeat_world w{};w.size=sizeof w;if(!h->services_.world(w))return 0;*out=w;return 1;}catch(...){return 0;}
}
uint32_t Host::cSpawnerHas(void* c,uint32_t family) {
    auto* h=static_cast<Host*>(c);
    try{return h->services_.spawnerHas?h->services_.spawnerHas(family):0;}catch(...){return 0;}
}
int Host::cSpawner(void* c,uint32_t family,uint32_t op,const void* in,uint64_t n,const void** out,uint64_t* outN) {
    auto* h=static_cast<Host*>(c);
    if(!out||!outN||(n&&!in)||!h->services_.spawner)return 0;
    int r=0;
    try{r=h->services_.spawner(family,op,std::string(static_cast<const char*>(in),size_t(n)),h->reply_);}
    catch(const std::exception& e){h->reply_=e.what();r=-1;}catch(...){h->reply_="unknown failure";r=-1;}
    *out=h->reply_.data();*outN=h->reply_.size();
    return r;
}
int Host::cBoss(void* c,uint32_t op,const void* in,uint64_t n,const void** out,uint64_t* outN) {
    auto* h=static_cast<Host*>(c);
    if(!out||!outN||(n&&!in)||!h->services_.boss)return 0;
    int r=0;
    try{r=h->services_.boss(op,std::string(static_cast<const char*>(in),size_t(n)),h->reply_);}
    catch(const std::exception& e){h->reply_=e.what();r=-1;}catch(...){h->reply_="unknown failure";r=-1;}
    *out=h->reply_.data();*outN=h->reply_.size();
    return r;
}
int64_t Host::cWeaponSlots(void* c) {
    auto* h=static_cast<Host*>(c);
    try{return h->services_.weaponSlots?h->services_.weaponSlots():-1;}catch(...){return -1;}
}
int32_t Host::cSlotsText(void* c,char* out,uint32_t cap) {
    auto* h=static_cast<Host*>(c);
    std::string t;
    try{if(!h->services_.slotsText||!h->services_.slotsText(t))return -1;}catch(...){return -1;}
    if(!out||!cap)return int32_t(std::min<size_t>(t.size(),INT32_MAX));
    const size_t k=std::min<size_t>(t.size(),cap-1);std::memcpy(out,t.data(),k);out[k]=0;
    return int32_t(k);
}
uint64_t Host::cNow(void* c) {
    auto* h=static_cast<Host*>(c);
    return h->services_.now?h->services_.now():steadyMs();
}
}
