#include "nametag.h"
#include "image.h"
#include "gamelayout.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::nametag {
std::u16string fromUtf8(const std::string& s){
    std::u16string out;
    for(size_t i=0;i<s.size()&&out.size()<Tag::MaxName;){
        unsigned char c=s[i];uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}else if((c>>5)==6){cp=c&0x1f;n=2;}else if((c>>4)==14){cp=c&0x0f;n=3;}else{++i;continue;}
        if(i+n>s.size()){break;}
        bool ok=true;for(size_t k=1;k<n;++k){unsigned char d=s[i+k];if((d>>6)!=2){ok=false;break;}cp=(cp<<6)|(d&0x3f);}
        i+=ok?n:1;
        if(!ok||cp<0x20||cp==0x7f||(cp>=0xd800&&cp<=0xdfff))continue;
#ifndef MUTANT_NAMETAG_MARKUP
        if(cp=='<'||cp=='>'||cp=='{'||cp=='}')continue;   // the UI's markup characters
#endif
        out.push_back(char16_t(cp));
    }
    return out;
}
std::vector<ds::CargoEvent> encode(const std::string& utf8){
    std::string s=utf8.substr(0,MaxBytes);
    if(utf8.size()>MaxBytes)while(!s.empty()&&(static_cast<unsigned char>(utf8[s.size()])>>6)==2)s.pop_back();   // whole characters
    std::vector<ds::CargoEvent> out;unsigned total=unsigned((s.size()+8)/9);
    if(!total){ds::CargoEvent e;e.type=WireType;out.push_back(e);return out;}
    for(unsigned k=0;k<total;++k){
        unsigned char b[9]{};for(unsigned i=0;i<9&&9*k+i<s.size();++i)b[i]=static_cast<unsigned char>(s[9*k+i]);
        ds::CargoEvent e;e.type=WireType;e.item=uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;
        uint64_t rest=0;for(int i=8;i>=4;--i)rest=rest<<8|b[i];
        e.ref=uint64_t(k)|uint64_t(total)<<4|rest<<8;out.push_back(e);}
    return out;
}
std::optional<std::string> Receiver::feed(const ds::CargoEvent& e){
    if(e.type!=WireType||e.ref>>48){pending_.clear();next_=total_=0;return std::nullopt;}
    unsigned index=unsigned(e.ref&15),total=unsigned(e.ref>>4&15);
    if(!total){pending_.clear();next_=total_=0;return std::string();}
#ifndef MUTANT_NAMETAG_ORDER
    if(total>(MaxBytes+8)/9||index>=total||(index==0?false:(index!=next_||total!=total_))){pending_.clear();next_=total_=0;return std::nullopt;}
#endif
    if(index==0){pending_.clear();total_=total;}
    unsigned char b[9];for(int i=0;i<4;++i)b[i]=static_cast<unsigned char>(e.item>>(8*i));
    for(int i=0;i<5;++i)b[4+i]=static_cast<unsigned char>(e.ref>>(8+8*i));
    for(auto x:b)if(x)pending_.push_back(char(x));
    next_=index+1;
    if(next_==total_){std::string done=pending_;pending_.clear();next_=total_=0;return done;}
    return std::nullopt;
}
void Tag::tick(bool permitted,const std::u16string& name,const std::array<double,3>* at,uint32_t colour,uint64_t nowMs){
    bool want=permitted&&at&&!name.empty();
    if(record_&&(!want||name!=name_)){api_.remove(record_);record_=0;log_("TAG removed\n");}
#ifndef MUTANT_NAMETAG_GIVEUP_FOREVER
    // Not wanted (the body hidden, a game event or a load, no point): the refusals so far are forgotten, so a label that
    // was refused while the HUD had no record list (a menu, a load) is tried again the next time its body is shown,
    // instead of staying off until the world changes or the player leaves.
    if(!want&&failures_){if(failures_>=MaxFailures)log_("TAG tried again when shown next\n");failures_=0;gaveUpAt_=0;}
#endif
    if(!want)return;
    for(double x:*at)if(!std::isfinite(x))return;
    if(!record_){
        if(failures_>=MaxFailures){
#ifndef MUTANT_NAMETAG_NO_RETRY
            if(!(nowMs&&gaveUpAt_&&nowMs>=gaveUpAt_+RetryMs))return;
            failures_=MaxFailures-1;gaveUpAt_=0;log_("TAG trying again\n");   // one more try: another refusal starts the wait again
#else
            return;
#endif
        }
        record_=api_.create(name,*at);
        if(!record_){++failures_;if(failures_>=MaxFailures)gaveUpAt_=nowMs;log_(failures_>=MaxFailures?"TAG refused (giving up)\n":"TAG refused\n");return;}
        name_=name;log_("TAG shown\n");
#ifndef MUTANT_COLOURS_TAG
        if(api_.tint)api_.tint(record_,colour);
#endif
        return;
    }
#ifndef MUTANT_NAMETAG_STILL
    api_.move(record_,*at);
#ifndef MUTANT_COLOURS_TAG
    if(api_.tint)api_.tint(record_,colour);
#endif
#endif
}
void Tag::forget(const char* why){
    // The world was replaced: the record is handed back to the native side, which unregisters it only from a list that
    // is still current (else it is left alone), so no stale label can stay when the game keeps its list across a load.
    if(record_){api_.remove(record_);log_(std::string("TAG dropped (")+why+")\n");}
    record_=0;failures_=0;gaveUpAt_=0;
}
// Players in one spot (all of them after an arrival, where the game puts every Sam on the same mark): one name above the other, by key, so
// two never swap. Farther away a name covers more metres of the picture, so the step grows with the distance.
bool overList(double x,double y,double metres){
#ifdef MUTANT_NAMETAG_OVER_LIST
    if(metres>0)return false;
#endif
    return metres>0&&x>=0&&x<ListRight&&y>ListTop&&y<ListBottom;}
void stack(const std::vector<Named>& named,std::vector<std::optional<std::array<double,3>>>& at,const std::array<double,3>* viewer){
    std::vector<size_t> order;
    for(size_t i=0;i<named.size()&&i<at.size();++i)if(named[i].body&&at[i])order.push_back(i);
    std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){return named[a].key<named[b].key;});
    for(size_t n=1;n<order.size();++n){
        auto& mine=*at[order[n]];
        const double away=viewer?std::hypot(mine[0]-(*viewer)[0],mine[1]-(*viewer)[1]):0;
        const double step=StackMetres+StackPerMetre*(std::isfinite(away)?away:0);
        for(bool moved=true;moved;){moved=false;
            for(size_t k=0;k<n;++k){const auto& other=*at[order[k]];
                if(std::hypot(mine[0]-other[0],mine[1]-other[1])<SameSpotMetres&&std::fabs(mine[2]-other[2])<step-1e-6){mine[2]=other[2]+step;moved=true;}}}
    }
}
void Tags::tick(bool permitted,const std::vector<Named>& named,const std::array<double,3>* viewer,uint64_t nowMs){
    // A key that is no longer listed (the player left, the partner's body is gone): its label goes with it.
#ifndef MUTANT_NAMETAG_TAGS_KEEP
    for(auto it=tags_.begin();it!=tags_.end();){
        bool listed=std::any_of(named.begin(),named.end(),[&](const Named& n){return n.key==it->first;});
        if(listed){++it;continue;}
        it->second->tick(false,u"",nullptr);it=tags_.erase(it);
    }
#endif
    // Where each body is. No label before the body exists, and none while it is hidden: the point comes from the body.
    std::vector<std::optional<std::array<double,3>>> at(named.size());
    for(size_t i=0;i<named.size();++i){
#ifndef MUTANT_NAMETAG_TAGS_MIX
        uint64_t body=named[i].body;
#else
        uint64_t body=named.front().body;
#endif
#ifndef MUTANT_NAMETAG_TAGS_BODY
#ifndef MUTANT_NAMETAG_TAGS_POINT
        if(body){if(where_)at[i]=where_(body);}
        else at[i]=named[i].at;   // no body: the point given (none: no label)
#else
        if(named[i].at)at[i]=named[i].at;else if(body&&where_)at[i]=where_(body);
#endif
#else
        if(where_)at[i]=where_(body?body:named.front().body);
#endif
    }
#ifndef MUTANT_NAMETAG_TAGS_STACK
    stack(named,at,viewer);
#endif
    // Which of them get a record: all, or with a limit key 0 and then the nearest, a holder counted KeepMetres nearer.
    std::vector<bool> chosen(named.size(),true);
    size_t candidates=0;for(auto& a:at)if(a)++candidates;
#ifndef MUTANT_NAMETAG_TAGS_LIMIT
    if(limit_&&candidates>limit_){
        std::vector<std::pair<double,size_t>> order;
        for(size_t i=0;i<named.size();++i){
            if(!at[i])continue;
            double d=double(order.size());   // without a viewer: as listed
#ifndef MUTANT_NAMETAG_TAGS_NEAREST
            if(viewer){d=std::sqrt(((*at[i])[0]-(*viewer)[0])*((*at[i])[0]-(*viewer)[0])+((*at[i])[1]-(*viewer)[1])*((*at[i])[1]-(*viewer)[1])+((*at[i])[2]-(*viewer)[2])*((*at[i])[2]-(*viewer)[2]));
                if(!std::isfinite(d))d=1e300;
#ifndef MUTANT_NAMETAG_TAGS_FLAP
                auto held=tags_.find(named[i].key);if(held!=tags_.end()&&held->second->record())d-=KeepMetres;
#endif
            }
#else
            (void)viewer;
#endif
#ifndef MUTANT_NAMETAG_TAGS_BODIES_FIRST
            // The players drawn as bodies before every label without a body (the cases on the ground, far players): the HUD
            // presents the nearest few records whoever made them, so a case lying nearer than a player must not take his place.
            if(!named[i].body)d+=BodilessAfter;
#endif
#ifndef MUTANT_NAMETAG_TAGS_FIRST
            if(named[i].key==0)d=-1e300;
#endif
            order.push_back({d,i});
        }
        std::stable_sort(order.begin(),order.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        std::fill(chosen.begin(),chosen.end(),false);
        for(size_t k=0;k<order.size()&&k<limit_;++k)chosen[order[k].second]=true;
    }
#else
    (void)viewer;
#endif
#ifndef MUTANT_NAMETAG_TAGS_EVENT
    bool allowed=permitted;
#else
    bool allowed=true;(void)permitted;
#endif
    // The ones that lose their record first, so the number registered never passes the limit within a tick.
    for(int pass=0;pass<2;++pass)for(size_t i=0;i<named.size();++i){
        bool show=allowed&&at[i].has_value()&&chosen[i];
        if(show!=(pass==1))continue;
        auto it=tags_.find(named[i].key);
        if(it==tags_.end()){
            auto key=named[i].key;auto log=log_;
            it=tags_.emplace(key,std::make_unique<Tag>(api_,[key,log](const std::string& row){
                if(!log)return;
                log(key&&row.rfind("TAG ",0)==0?"TAG player "+std::to_string(key)+" "+row.substr(4):row);})).first;
        }
        it->second->tick(show,named[i].name,show?&*at[i]:nullptr,named[i].colour,nowMs);
    }
}
void Tags::forget(const char* why){
    for(auto& [key,tag]:tags_){
        tag->forget(why);
#ifdef MUTANT_NAMETAG_TAGS_FORGET
        break;
#endif
    }
}
size_t Tags::shown() const {size_t n=0;for(auto& [key,tag]:tags_)if(tag->record())++n;return n;}
namespace records {
namespace {
int32_t& i32(uint8_t* p,size_t at){return *reinterpret_cast<int32_t*>(p+at);}
int32_t i32(const uint8_t* p,size_t at){int32_t v;std::memcpy(&v,p+at,4);return v;}
}
void join(uint8_t* list,uint8_t* record,const Ops& ops){
    ops.lock(list+Lock);
    i32(record,Id)=i32(list,NextId);
    ops.append(list+Array,record);
#ifndef MUTANT_NAMETAG_SAME_ID
    ++i32(list,NextId);
#endif
    ops.unlock(list+Lock);
}
size_t leave(uint8_t* list,const uint8_t* record,const Ops& ops){
    ops.lock(list+Lock);
    const int32_t id=i32(record,Id);size_t gone=0;
    for(int32_t i=i32(list,Array)-1;i>=0;--i){
        auto* data=*reinterpret_cast<uint8_t***>(list+Data);
        if(!data||i32(data[i],Id)!=id)continue;
        const int32_t count=i32(list,Array);
#ifndef MUTANT_NAMETAG_REMOVE_LAST
        std::memmove(data+i,data+i+1,size_t(count-1-i)*sizeof(void*));
#endif
        i32(list,Array)=count-1;++gone;
    }
    ops.unlock(list+Lock);
    return gone;
}
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native name tag API requires Windows");
#else
    // The hologram-name record is registered and unregistered by the mod (records above), as the game's constructor and
    // destructor do: the list's lock, its next id, the game's Array append; its text is the native UI string made from
    // UTF-16, assigned and released by the game's string calls (as 0x2d8799c..0x2d87a3e use them). The empty string a
    // new record starts with is the game's shared one (its reference count taken, as the constructor does).
    // Xbox: from UTF-16 and assign are the same functions compiled otherwise (the init inlined; assign's jump shorter).
    static const codepins::Table entries={
        {"tag list append",game::World::ArrayAppend,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}}}},
        {"tag string from UTF-16",0x191ca20,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}}},
        {"tag string assign",0x191caf0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x09,0x48,0x3b,0x0a,0x74,0x22},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x09,0x48,0x3b,0x0a,0x74,0x1c}}}},
        {"tag string release",0x191cad0,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f}}};
    static codepins::Once checked;checked.require(s,entries,"tag functions");
    using AppendFn=int32_t(*)(void*,void*);using StrFn=void(*)(void*,const char16_t*);using AssignFn=void(*)(void*,const void*);using ReleaseFn=void(*)(void*);
    auto append=reinterpret_cast<AppendFn>(s.base+entries[0].rva);
    auto make=reinterpret_cast<StrFn>(s.base+entries[1].rva);auto assign=reinterpret_cast<AssignFn>(s.base+entries[2].rva);
    auto release=reinterpret_cast<ReleaseFn>(s.base+entries[3].rva);
    const uint64_t listSlot=s.base+game::UIHub::Slot,emptyText=s.base+EmptyText;auto* sp=&s;
    if(image::unmapped(emptyText))throw std::runtime_error("tag functions: the empty string has no place in this game build");
    records::Ops ops;
    ops.lock=[](uint8_t* l){AcquireSRWLockExclusive(reinterpret_cast<PSRWLOCK>(l));};
    ops.unlock=[](uint8_t* l){ReleaseSRWLockExclusive(reinterpret_cast<PSRWLOCK>(l));};
    ops.append=[append](uint8_t* a,uint8_t* r){append(a,r);};
    auto place=[](unsigned char* r,const std::array<double,3>& at){float v[4]={float(at[0]),float(at[1]),float(at[2]),0.f};std::memcpy(r,v,16);};
    Api a;
    // The list each record joined: a record is only unregistered from the list that is current now; one whose list
    // was replaced (a new world) is left as it is, never freed, since the old list may still point at it.
    auto lists=std::make_shared<std::map<uint64_t,uint64_t>>();
    auto currentList=[sp,listSlot]()->uint64_t{uint64_t owner=0,list=0;if(!sp->read(listSlot,&owner,8)||!owner||!sp->read(owner+0xf0,&list,8))return 0;return list;};
    a.create=[sp,emptyText,ops,make,assign,release,currentList,lists,place](const std::u16string& name,const std::array<double,3>& at)->uint64_t{
        uint64_t list=currentList(),empty=0;if(!list)return 0;   // no record list
        if(!sp->read(emptyText,&empty,8)||!empty)return 0;
        auto* r=static_cast<unsigned char*>(::operator new(records::Size,std::align_val_t(16)));std::memset(r,0,records::Size);
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(empty));std::memcpy(r+records::Text,&empty,8);
        records::join(reinterpret_cast<uint8_t*>(list),r,ops);(*lists)[reinterpret_cast<uint64_t>(r)]=list;
        alignas(16) unsigned char text[16]{};make(text,name.c_str());assign(r+records::Text,text);release(text);
        place(r,at);return reinterpret_cast<uint64_t>(r);};
    a.move=[place](uint64_t r,const std::array<double,3>& at){place(reinterpret_cast<unsigned char*>(r),at);};
    a.remove=[ops,release,currentList,lists](uint64_t r){
        auto it=lists->find(r);if(it==lists->end())return;
        const uint64_t list=it->second;bool same=list==currentList();lists->erase(it);
        if(!same)return;   // its list is gone or replaced: leak the 0x30 bytes rather than free what it may point at
        records::leave(reinterpret_cast<uint8_t*>(list),reinterpret_cast<const uint8_t*>(r),ops);
        release(reinterpret_cast<unsigned char*>(r)+records::Text);
        ::operator delete(reinterpret_cast<void*>(r),std::align_val_t(16));};
    return a;
#endif
}
}
