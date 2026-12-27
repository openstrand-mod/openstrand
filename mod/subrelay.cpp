#include "subrelay.h"
#include "image.h"
#include "../common/hash.h"
#include "../world/orderflags.h"
#include "codepatch.h"
#include "codepins.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <utility>
namespace mod::subrelay {
uint64_t hashKey(const uint8_t k[16]){
    const uint64_t h=common::fnv1a64Bytes(k,16,common::Fnv64ShortBasis);
    return (h^(h>>52))&world::orderflags::SubtitleKeyMost;
}
groupevents::Event show(const Line& l){
    groupevents::Event e;e.kind="subtitle";e.key=int64_t(l.key);e.value=1;e.text=l.text;e.speaker=l.speaker;
    e.data={double(l.kind),double(l.word5),double(l.word6),double(l.mode)};return e;
}
groupevents::Event remove(uint64_t key){groupevents::Event e;e.kind="subtitle";e.key=int64_t(key);e.value=0;return e;}
bool Book::hear(const groupevents::Event& e,Line& out,uint64_t now,bool elsewhere){
    if(e.kind!="subtitle"||e.own||e.value!=1||e.party<=0||e.key<1||e.data.size()!=4)return false;
    const uint64_t k=uint64_t(e.key);
#ifndef MUTANT_SUBRELAY_STALE
    if(e.age>=StaleAgeS)return false;    // over in the sender's game already
#endif
#ifndef MUTANT_SUBRELAY_FAR
    if(elsewhere)return false;              // for those around the speaker, with nothing of their own on
#endif
#ifndef MUTANT_SUBRELAY_OWN_TALK
    if(ownAt_&&now<ownAt_+OwnTalkMs)return false;
    for(auto& r:recent_)if(!r.second)return false;   // a line of this game's own is up
#endif
    for(auto i=recent_.begin();i!=recent_.end();)i=(i->second&&now>=i->second+RecentMs)?recent_.erase(i):std::next(i);
#ifndef MUTANT_SUBRELAY_LOCAL
    if(recent_.count(k))return false;    // this game plays the scene (or did, or a friend's copy was up): seen already
#endif
#ifndef MUTANT_SUBRELAY_REPEAT
    if(shown_.count(k))return false;
#endif
    shown_[k]=now;
    out.key=k;out.text=e.text;out.speaker=e.speaker;out.kind=uint8_t(e.data[0]);out.word5=uint32_t(e.data[1]);out.word6=uint32_t(e.data[2]);out.mode=uint8_t(e.data[3]);
    return true;
}
std::vector<uint64_t> Book::localShown(uint64_t key,uint64_t now){
    recent_[key]=0;ownAt_=now?now:1;
    std::vector<uint64_t> out;
#ifndef MUTANT_SUBRELAY_LOCAL_LATE
    for(auto& r:shown_){out.push_back(r.first);if(r.first!=key)recent_[r.first]=now?now:1;}
    shown_.clear();
#endif
    return out;
}
void Book::localRemoved(uint64_t key,uint64_t now){recent_[key]=now?now:1;ownAt_=now?now:1;}
bool Book::removeOf(const groupevents::Event& e,uint64_t& key,uint64_t now){
    if(e.kind!="subtitle"||e.own||e.value!=0||e.key<1)return false;
    key=uint64_t(e.key);if(!shown_.erase(key))return false;
#ifndef MUTANT_SUBRELAY_HEARD
    recent_[key]=now?now:1;
#endif
    return true;
}
std::vector<uint64_t> Book::expired(uint64_t now){
    std::vector<uint64_t> out;
#ifndef MUTANT_SUBRELAY_EXPIRE
    for(auto i=shown_.begin();i!=shown_.end();)if(now>=i->second+ShownMostMs){out.push_back(i->first);recent_[i->first]=now;i=shown_.erase(i);}else ++i;
#endif
    return out;
}
void Book::leave(uint64_t now){
#ifdef MUTANT_SUBRELAY_LEAVE
    shown_.clear();
#endif
    for(auto& r:recent_)if(!r.second)r.second=now?now:1;
}
void keyBytes(uint64_t hash,uint8_t out[16]){std::memset(out,0,16);std::memcpy(out,&hash,8);}
static const codepins::Table& pins(){
    static const codepins::Table t={
        {"subtitle request",RequestRva,{0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x83,0xb9,0x10,0x06,0x00,0x00,0x00}},
        {"subtitle remove",RemoveRva,{0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8b,0x89,0x10,0x06,0x00,0x00}},
    };
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    if(auto w=once.verify(s,pins());!w.empty())return w;
    uint64_t a=0,b=0;
    if(!s.read(s.base+VtableSlotShow,&a,8)||a!=s.base+RequestRva||!s.read(s.base+VtableSlotRemove,&b,8)||b!=s.base+RemoveRva)return "the subtitle owner's vtable slots are not the request and the remove";
    return {};
}
#ifdef _WIN32
namespace {
std::atomic<bool> in{false};std::atomic<uint64_t> n{0};
const discovery::Sampler* sampler=nullptr;mod::ImageBase image={};
std::mutex lock;std::vector<Seen> ring;
thread_local int applying=0;
codepatch::Group group("subtitle capture");
constexpr size_t RingMax=64;
std::string readLoc(uint64_t obj,uint8_t guid[16]=nullptr,uint8_t* mode=nullptr){
    uint64_t vt=0;uint16_t len=0;uint64_t p=0;
    if(!obj||!sampler->read(obj,&vt,8)||vt!=image+LocVtableRva||!sampler->read(obj+LocLength,&len,2)||!sampler->read(obj+LocText,&p,8))return {};
    if(guid)sampler->read(obj+8,guid,16);
    if(mode)sampler->read(obj+LocMode,mode,1);
    if(!p||!len)return {};
    std::string s(len>world::orderflags::SubtitleTextMost?world::orderflags::SubtitleTextMost:len,'\0');
    if(!sampler->read(p,s.data(),s.size()))return {};
    return s;
}
using ShowFn=void(*)(uint64_t,uint64_t,uint64_t,const uint8_t*,uint32_t,uint32_t);
void stubShow(uint64_t ui,uint64_t text,uint64_t speaker,const uint8_t* key,uint32_t p5,uint32_t p6){
    if(!applying){
        Seen r;r.show=true;r.p5=p5;r.p6=p6;
        if(key)sampler->read(reinterpret_cast<uint64_t>(key),r.key,16);
        r.text=readLoc(text,nullptr,&r.mode);r.speaker=readLoc(speaker);
        n.fetch_add(1);std::lock_guard<std::mutex> g(lock);if(ring.size()<RingMax)ring.push_back(std::move(r));}
    reinterpret_cast<ShowFn>(image+RequestRva)(ui,text,speaker,key,p5,p6);
}
void stubRemove(uint64_t ui,const uint8_t* key){
    if(!applying){
        Seen r;r.show=false;if(key)sampler->read(reinterpret_cast<uint64_t>(key),r.key,16);
        std::lock_guard<std::mutex> g(lock);if(ring.size()<RingMax)ring.push_back(std::move(r));}
    reinterpret_cast<void(*)(uint64_t,const uint8_t*)>(image+RemoveRva)(ui,key);
}
struct Fake {alignas(16) uint8_t obj[0x40];uint8_t text[world::orderflags::SubtitleTextMost+16];};
Fake pool[32];unsigned poolNext=0;
}
std::string install(discovery::Sampler& s){
    if(in.load())return {};
    if(auto w=verify(s);!w.empty())return w;
    sampler=&s;image=s.base;std::string why;
    if(!group.apply({codepatch::slot("subtitle request",s.base+VtableSlotShow,reinterpret_cast<uint64_t>(&stubShow),s.base+RequestRva),
                     codepatch::slot("subtitle remove",s.base+VtableSlotRemove,reinterpret_cast<uint64_t>(&stubRemove),s.base+RemoveRva)},why))return why;
    in=true;return {};
}
bool installed(){return in.load();}
std::vector<Seen> takeSeen(){std::lock_guard<std::mutex> g(lock);return std::exchange(ring,{});}
uint64_t seenCount(){return n.load();}
uint64_t findUi(const discovery::Sampler& s){
    uint64_t mgr=0,player=0,ui=0,vt=0;
    if(!s.read(s.base+PlayerMgrRva,&mgr,8)||!mgr)return 0;
    player=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(s.base+PlayerFindRva)(mgr,0);
    if(!player||!s.read(player+PlayerUi,&ui,8)||!ui||!s.read(ui,&vt,8)||vt!=s.base+UiVtableRva)return 0;
    return ui;
}
bool apply(const discovery::Sampler& s,const Line& l){
    if(!in.load()||l.text.empty()||l.text.size()>world::orderflags::SubtitleTextMost)return false;
    const uint64_t ui=findUi(s);if(!ui)return false;
    Fake& f=pool[poolNext++%32];std::memset(&f,0,sizeof f);
    uint8_t key[16];keyBytes(l.key,key);
    const uint64_t vt=s.base+LocVtableRva;std::memcpy(f.obj,&vt,8);std::memcpy(f.obj+8,key,16);
    const uint32_t ref=0x100000;std::memcpy(f.obj+LocRefcount,&ref,4);   // never 1 in the low 22 bits: the game's release never destroys it
    const uint64_t p=reinterpret_cast<uint64_t>(f.text);std::memcpy(f.obj+LocText,&p,8);
    std::memcpy(f.text,l.text.data(),l.text.size());const uint16_t len=uint16_t(l.text.size());std::memcpy(f.obj+LocLength,&len,2);
    f.obj[0x2a]=l.mode;
    ++applying;reinterpret_cast<ShowFn>(s.base+RequestRva)(ui,reinterpret_cast<uint64_t>(f.obj),0,key,l.word5,0);--applying;
    return true;
}
bool applyRemove(const discovery::Sampler& s,uint64_t k){
    if(!in.load())return false;
    const uint64_t ui=findUi(s);if(!ui)return false;
    uint8_t key[16];keyBytes(k,key);
    ++applying;reinterpret_cast<void(*)(uint64_t,const uint8_t*)>(s.base+RemoveRva)(ui,key);--applying;return true;
}
#else
std::string install(discovery::Sampler&){return "the subtitle relay requires the game";}
bool installed(){return false;}
std::vector<Seen> takeSeen(){return {};}
uint64_t seenCount(){return 0;}
uint64_t findUi(const discovery::Sampler&){return 0;}
bool apply(const discovery::Sampler&,const Line&){return false;}
bool applyRemove(const discovery::Sampler&,uint64_t){return false;}
#endif
}
