// Code and slot patches in the game, one way (codepatch.h). The Windows backend below is the only place in the mod that
// changes page protection, allocates executable pages or flushes the instruction cache (tools/codepatch_audit.py).
#include "codepatch.h"
#include "codepins.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::codepatch {
namespace {
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
const hotload::Patch* find(const hotload::PatchTable& t,uint32_t id){
    for(const auto& p:t.all())if(p.id==id)return &p;
    return nullptr;}
}
Store storeFor(uint64_t at,size_t n){
#ifndef MUTANT_CODEPATCH_NEVER_ATOMIC
    if(n&&n<=8&&(at&7)+n<=8)return Store::Atomic8;
#endif
    if((n==2||n==4||n==8)&&(at&63)+n<=64)return Store::Single;
    return Store::Copy;
}
void store(uint64_t at,const void* in,size_t n,bool executable){
    switch(storeFor(at,n)){
    case Store::Atomic8:{
        auto* word=reinterpret_cast<uint64_t*>(at&~uint64_t(7));
        uint64_t was=__atomic_load_n(word,__ATOMIC_ACQUIRE),now=0;
        do{now=was;std::memcpy(reinterpret_cast<uint8_t*>(&now)+(at&7),in,n);}
        while(!__atomic_compare_exchange_n(word,&was,now,false,__ATOMIC_SEQ_CST,__ATOMIC_ACQUIRE));
        return;}
    case Store::Single:
        if(n==2){uint16_t v;std::memcpy(&v,in,2);*reinterpret_cast<volatile uint16_t*>(at)=v;}
        else if(n==4){uint32_t v;std::memcpy(&v,in,4);*reinterpret_cast<volatile uint32_t*>(at)=v;}
        else {uint64_t v;std::memcpy(&v,in,8);*reinterpret_cast<volatile uint64_t*>(at)=v;}
        return;
    case Store::Copy:
        if(executable){detail::copyExecutable(at,in,n,[](void* out,const void* src,size_t len){std::memcpy(out,src,len);});return;}
        std::memcpy(reinterpret_cast<void*>(at),in,n);return;
    }
}

// ---- The backend.
namespace {
#ifdef _WIN32
class WinMemory final : public Memory {
public:
    bool read(uint64_t a,void* out,size_t n) override {
        SIZE_T got=0;
        return a>=0x10000&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(a),out,n,&got)&&got==n;}
    bool write(uint64_t a,const void* in,size_t n) override {
        if(!a||!n)return false;
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(a),&info,sizeof info)||info.State!=MEM_COMMIT)return false;
        const DWORD exec=PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
        const bool code=(info.Protect&exec)!=0;
        DWORD old=0;
        if(!VirtualProtect(reinterpret_cast<void*>(a),n,code?PAGE_EXECUTE_READWRITE:PAGE_READWRITE,&old))return false;
        store(a,in,n,code);
        DWORD back=0;
        if(!VirtualProtect(reinterpret_cast<void*>(a),n,old,&back)){std::lock_guard<std::mutex> l(lock_);++left_;}
        if(code)FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(a),n);
        return true;}
    uint8_t* pages(uint64_t around,size_t bytes,bool executable) override {
        const DWORD protect=executable?PAGE_EXECUTE_READWRITE:PAGE_READWRITE;
        if(!around)return static_cast<uint8_t*>(VirtualAlloc(nullptr,bytes,MEM_RESERVE|MEM_COMMIT,protect));
        // Upward from `around` in allocation-granularity steps, every candidate within a rel32 of it.
        const uint64_t step=0x10000,reach=0x7f000000;
        for(uint64_t at=(around+step-1)&~(step-1);at+bytes<around+reach;at+=step)
            if(auto* p=VirtualAlloc(reinterpret_cast<void*>(at),bytes,MEM_RESERVE|MEM_COMMIT,protect))return static_cast<uint8_t*>(p);
        return nullptr;}
    void release(void* p) override {if(p)VirtualFree(p,0,MEM_RELEASE);}
    void flush(const void* code,size_t n) override {FlushInstructionCache(GetCurrentProcess(),code,n);}
    size_t protectionsLeft() const override {std::lock_guard<std::mutex> l(lock_);return left_;}
private:
    mutable std::mutex lock_;size_t left_=0;
};
uint64_t imageEnd(){
    const auto* base=reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));if(!base)return 0;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    return reinterpret_cast<uint64_t>(base)+nt->OptionalHeader.SizeOfImage;}
#else
// Plain memory (the fake game, the hot-reload host's own test): stores as above, no protection, no executable pages.
class PlainMemory final : public Memory {
public:
    bool read(uint64_t a,void* out,size_t n) override {if(!a)return false;std::memcpy(out,reinterpret_cast<const void*>(a),n);return true;}
    bool write(uint64_t a,const void* in,size_t n) override {if(!a||!n)return false;store(a,in,n);return true;}
    uint8_t* pages(uint64_t,size_t bytes,bool executable) override {
        return executable?nullptr:static_cast<uint8_t*>(std::calloc(1,bytes));}
    void release(void* p) override {std::free(p);}
    void flush(const void*,size_t) override {}
};
uint64_t imageEnd(){return 0;}
#endif
}
Memory& process(){
#ifdef _WIN32
    static WinMemory m;
#else
    static PlainMemory m;
#endif
    return m;}
hotload::PatchTable& table(){static hotload::PatchTable t;return t;}
std::mutex& tableLock(){static std::mutex m;return m;}
void unpatch(uint64_t at,uint8_t* bytes,size_t n){
    std::lock_guard<std::mutex> l(tableLock());
    for(const auto& p:table().all()){
        const uint64_t from=std::max(at,p.address),to=std::min(at+n,p.address+p.patched.size());
        if(from>=to)continue;
#ifndef MUTANT_CODEPATCH_UNPATCH_FOREIGN
        if(std::memcmp(bytes+(from-at),p.patched.data()+(from-p.address),size_t(to-from)))continue;
#endif
        std::memcpy(bytes+(from-at),p.original.data()+(from-p.address),size_t(to-from));}
}
uint8_t* dataPages(size_t bytes){return process().pages(0,bytes,false);}
void releasePages(void* p){process().release(p);}

// ---- Jump encoder.
size_t size(Jump j){
    switch(j){case Jump::Rax12:return 12;case Jump::R11_13:return 13;case Jump::Ind14:return 14;case Jump::Rel5:case Jump::Call5:return 5;}
    return 0;}
std::optional<int32_t> rel32(uint64_t next,uint64_t to){
    const int64_t d=int64_t(to-next);
#ifndef MUTANT_CODEPATCH_REACH_UNCHECKED
    if(d<INT32_MIN||d>INT32_MAX)return std::nullopt;
#endif
    return int32_t(d);}
std::vector<uint8_t> bytesOf(uint64_t v){std::vector<uint8_t> b(8);std::memcpy(b.data(),&v,8);return b;}
std::vector<uint8_t> bytesOf(int32_t v){std::vector<uint8_t> b(4);std::memcpy(b.data(),&v,4);return b;}
std::vector<uint8_t> jump(Jump form,uint64_t from,uint64_t to,size_t length,uint8_t fill){
    const size_t n=size(form);if(length&&length<n)return {};
    std::vector<uint8_t> b;auto add=[&](std::initializer_list<uint8_t> x){b.insert(b.end(),x);};
    auto imm=[&](uint64_t v){const auto e=bytesOf(v);b.insert(b.end(),e.begin(),e.end());};
    switch(form){
    case Jump::Rax12:add({0x48,0xb8});imm(to);add({0xff,0xe0});break;
    case Jump::R11_13:add({0x49,0xbb});imm(to);add({0x41,0xff,0xe3});break;
    case Jump::Ind14:add({0xff,0x25,0,0,0,0});imm(to);break;
    case Jump::Rel5:case Jump::Call5:{
        const auto d=rel32(from+5,to);if(!d)return {};
        b.push_back(form==Jump::Rel5?0xe9:0xe8);const auto e=bytesOf(*d);b.insert(b.end(),e.begin(),e.end());break;}
    }
    if(length>b.size())b.resize(length,fill);
    return b;}

// ---- Arena.
uint8_t* Arena::take(size_t bytes){
    if(!bytes)return nullptr;
#ifndef MUTANT_CODEPATCH_ARENA_UNALIGNED
    const size_t want=(bytes+Align-1)&~(Align-1);
#else
    const size_t want=bytes;
#endif
    std::lock_guard<std::mutex> l(lock_);
    if(want>Chunk){   // a piece larger than a chunk gets pages of its own
        auto* p=memory_.pages(near_,want,true);if(p){++chunks_;used_+=want;}
        return p;}
    if(!chunk_||left_<want){
        auto* p=memory_.pages(near_,Chunk,true);if(!p)return nullptr;
        chunk_=p;left_=Chunk;++chunks_;}
    uint8_t* at=chunk_+(Chunk-left_);left_-=want;used_+=want;
    return at;}
uint8_t* Arena::put(const void* code,size_t bytes){
    uint8_t* p=take(bytes);if(!p)return nullptr;
    std::memcpy(p,code,bytes);memory_.flush(p,bytes);return p;}
Arena& arena(){static Arena a(process(),imageEnd());return a;}

// ---- Items and groups.
Item code(std::string what,uint64_t at,std::vector<uint8_t> bytes,std::vector<uint8_t> expect){
    Item i;i.what=std::move(what);i.at=at;i.bytes=std::move(bytes);i.expect=std::move(expect);return i;}
Item slot(std::string what,uint64_t at,uint64_t value,std::optional<uint64_t> expect){
    Item i;i.what=std::move(what);i.at=at;i.bytes=bytesOf(value);if(expect)i.expect=bytesOf(*expect);i.atomic=true;return i;}
bool Group::apply(const std::vector<Item>& items,std::string& why){
    std::lock_guard<std::mutex> l(tableLock());
    auto& m=memory();auto& t=patches();const size_t left=m.protectionsLeft();
    std::vector<uint32_t> mine;
    auto refuse=[&](const Item& item,const std::string& reason){
        why=name_+" "+item.what+": "+reason;
#ifndef MUTANT_CODEPATCH_NO_ROLLBACK
        for(auto it=mine.rbegin();it!=mine.rend();++it){std::string w;
            if(!t.remove(m,*it,w))why+="; and could not put back: "+w;}
#endif
        return false;};
    for(const auto& item:items){
#ifndef MUTANT_CODEPATCH_ALIGN_UNCHECKED
        if(item.atomic&&storeFor(item.at,item.bytes.size())!=Store::Atomic8)
            return refuse(item,"not inside one aligned 8-byte word at "+hex(item.at));
#endif
        if(!item.expect.empty()&&item.expect.size()!=item.bytes.size())return refuse(item,"expected bytes of another size");
        std::string w;
        const uint32_t id=t.install(m,hotload::Owner::Resident,name_+" "+item.what,item.at,item.bytes,item.expect.empty()?nullptr:&item.expect,w);
        if(!id)return refuse(item,w);
        mine.push_back(id);
    }
    ids_.insert(ids_.end(),mine.begin(),mine.end());
    if(!table_)codepins::ownPatches.store(&unpatch,std::memory_order_release);
    if(m.protectionsLeft()>left)why=name_+": a page's protection was not put back";
    return true;}
bool Group::restore(std::string& why){
    std::lock_guard<std::mutex> l(tableLock());
    auto& m=memory();auto& t=patches();
    bool ok=true;std::vector<uint32_t> kept;
    for(auto it=ids_.rbegin();it!=ids_.rend();++it){
        const auto* p=find(t,*it);if(!p)continue;   // restoreAll() took it back already
        std::vector<uint8_t> now(p->original.size());
#ifndef MUTANT_CODEPATCH_RESTORE_ANY
        if(m.read(p->address,now.data(),now.size())&&now==p->original){t.forget(*it);continue;}   // back already
#endif
        std::string w;
        if(!t.remove(m,*it,w)){ok=false;if(why.empty())why=name_+": "+w;kept.insert(kept.begin(),*it);}
    }
    ids_=std::move(kept);
    return ok;}
bool Group::live() const{
    std::lock_guard<std::mutex> l(tableLock());
    for(auto id:ids_)if(find(patches(),id))return true;
    return false;}
hotload::PatchTable::Restore restoreAll(Memory& m,hotload::PatchTable& t){
    std::lock_guard<std::mutex> l(tableLock());
    return t.restoreOwner(m,hotload::Owner::Resident);}
hotload::PatchTable::Restore restoreAll(){return restoreAll(process(),table());}
}
