#include "itemnames.h"
#include "commands.h"
#include "ordernames.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
namespace mod::itemnames {
namespace {
constexpr uint64_t ItemName=0x20,ItemAmount=0x48,ItemWeight=0x50;
// An order's lists of cargo: a delivery's, a story order's, and what lies out in the world to be found (live: order 1), whose entries hold the place too.
struct List {uint64_t at,stride,cargo;};
constexpr List OrderLists[]={{0xd0,8,0},{0xe8,8,0},
#ifndef MUTANT_ITEMNAMES_NOT_FOUND_ONES
    {0xf8,0x48,0x28},
#endif
};
constexpr uint64_t BaggageItem=0x20,BaggageHash=0x48;constexpr int32_t BaggageMost=128;
}
std::string filled(const std::string& name,double amount){
    const auto at=name.find("{0}");if(at==std::string::npos)return name;
    std::string t=name;
    if(amount>=1)return t.replace(at,3,std::to_string(int64_t(std::llround(amount))));
    // Without an amount: "Resins ({0})" is "Resins". The brackets may be the wide ones of Chinese and Japanese.
    size_t from=at,to=at+3;
    for(const auto& [open,close]:{std::pair<std::string,std::string>{"(",")"},{"\xEF\xBC\x88","\xEF\xBC\x89"},{"[","]"}})
        if(from>=open.size()&&t.compare(from-open.size(),open.size(),open)==0&&t.compare(to,close.size(),close)==0){from-=open.size();to+=close.size();break;}
    t.erase(from,to-from);while(!t.empty()&&t.back()==' ')t.pop_back();
    return t;}
double heavy(const Item& i,double amount){return i.amount>1&&amount>=1&&amount<double(i.amount)?double(i.weight)*amount/double(i.amount):double(i.weight);}
void Reader::list(const discovery::Sampler& s,mod::ImageBase base){
    using namespace mod::commands::debugoffsets;uint64_t manager=0,entries=0;uint32_t cap=0;
    if(!s.read(base+Definitions,&manager,8)||!manager||!s.read(manager+Entries,&entries,8)||!entries||!s.read(manager+Capacity,&cap,4)||!cap||cap>SlotsMost)return;
    std::vector<uint8_t> all(size_t(cap)*EntryStride);if(!s.read(entries,all.data(),all.size()))return;
    for(size_t i=0;i<cap;++i){const auto* e=all.data()+i*EntryStride;uint32_t used=0,key=0;uint64_t item=0;std::memcpy(&used,e,4);std::memcpy(&key,e+EntryKey,4);std::memcpy(&item,e+EntryDefinition,8);
#ifndef MUTANT_ITEMNAMES_FREE_SLOTS
        if(!used)continue;   // a free one keeps what was in it
#endif
        if(key&&item)at_.emplace(key,item);}}
bool Reader::order(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource){
    if(!resource)return false;
    for(const auto& l:OrderLists){
        int32_t count=0;uint64_t data=0;if(!s.read(resource+l.at,&count,4)||!s.read(resource+l.at+8,&data,8))return false;
        if(count<=0||count>BaggageMost||!data)continue;
        for(int32_t i=0;i<count;++i){uint64_t b=0,vtable=0,item=0;uint32_t hash=0;
            if(!s.read(data+l.stride*uint64_t(i)+l.cargo,&b,8)||!b||!s.read(b,&vtable,8))continue;
#ifndef MUTANT_ITEMNAMES_ANY_LIST
            if(vtable!=base+BaggageVtable)continue;   // the same place holds something else in other kinds of orders
#endif
            if(s.read(b+BaggageItem,&item,8)&&s.read(b+BaggageHash,&hash,4)&&hash&&item)ordered_[hash]=item;}}
    return true;}
const Item* Reader::find(const discovery::Sampler& s,mod::ImageBase base,uint32_t hash,uint64_t now){
    if(const auto k=read_.find(hash);k!=read_.end())return &k->second;
    const auto from=ordered_.find(hash);const bool his=from!=ordered_.end();
    if(!his&&at_.empty()){if(tried_&&now<triedAt_+AgainMs)return nullptr;tried_=true;triedAt_=now;list(s,base);}
    const auto a=his?from:at_.find(hash);if(!his&&a==at_.end())return nullptr;
    uint64_t text=0;uint32_t own=0,amount=0;Item x;
    if(!s.read(a->second+mod::commands::debugoffsets::DefinitionName,&own,4)||(!his&&own!=hash)||!s.read(a->second+ItemName,&text,8)||!s.read(a->second+ItemAmount,&amount,4)||!s.read(a->second+ItemWeight,&x.weight,4))return nullptr;
    if(const auto t=ordernames::textOf(s,base,text))x.name=*t;else return nullptr;
    if(x.name.find_first_not_of("-\xE2\x80\x94 ")==std::string::npos)x.name.clear();   // the game's own "not to be named"
    x.amount=float(std::min<uint32_t>(amount,1u<<20));
    if(!std::isfinite(x.weight)||x.weight<0)x.weight=0;
    return &read_.emplace(hash,std::move(x)).first->second;}
std::string Reader::name(const discovery::Sampler& s,mod::ImageBase base,uint32_t hash,double amount,uint64_t now){
    const auto* i=find(s,base,hash,now);return i?filled(i->name,amount):std::string();}
}
