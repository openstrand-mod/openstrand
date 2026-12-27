#include "itemnames.h"
#include "commands.h"
#include "ordernames.h"
#include <cmath>
#include <cstring>
#include <vector>
namespace mod::itemnames {
namespace {
constexpr uint64_t ItemName=0x20,ItemHash=0x30,ItemAmount=0x48,ItemWeight=0x50;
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
void Reader::list(const discovery::Sampler& s,mod::ImageBase base){
    using namespace mod::commands::debugoffsets;uint64_t manager=0,entries=0;uint32_t cap=0;
    if(!s.read(base+Definitions,&manager,8)||!manager||!s.read(manager+Entries,&entries,8)||!entries||!s.read(manager+Capacity,&cap,4)||!cap||cap>SlotsMost)return;
    std::vector<uint8_t> all(size_t(cap)*EntryStride);if(!s.read(entries,all.data(),all.size()))return;
    for(size_t i=0;i<cap;++i){const auto* e=all.data()+i*EntryStride;uint32_t used=0,key=0;uint64_t item=0;std::memcpy(&used,e,4);std::memcpy(&key,e+EntryKey,4);std::memcpy(&item,e+EntryDefinition,8);
#ifndef MUTANT_ITEMNAMES_FREE_SLOTS
        if(!used)continue;   // a free one keeps what was in it
#endif
        if(key&&item)at_.emplace(key,item);}}
const Item* Reader::find(const discovery::Sampler& s,mod::ImageBase base,uint32_t hash,uint64_t now){
    if(const auto k=read_.find(hash);k!=read_.end())return &k->second;
    if(at_.empty()){if(tried_&&now<triedAt_+AgainMs)return nullptr;tried_=true;triedAt_=now;list(s,base);}
    const auto a=at_.find(hash);if(a==at_.end())return nullptr;
    uint64_t text=0;uint32_t own=0;Item x;
    if(!s.read(a->second+ItemHash,&own,4)||own!=hash||!s.read(a->second+ItemName,&text,8)||!s.read(a->second+ItemAmount,&x.amount,4)||!s.read(a->second+ItemWeight,&x.weight,4))return nullptr;
    if(const auto t=ordernames::textOf(s,base,text))x.name=*t;else return nullptr;
    if(!std::isfinite(x.amount)||x.amount<0)x.amount=0;
    if(!std::isfinite(x.weight)||x.weight<0)x.weight=0;
    return &read_.emplace(hash,std::move(x)).first->second;}
std::string Reader::name(const discovery::Sampler& s,mod::ImageBase base,uint32_t hash,double amount,uint64_t now){
    const auto* i=find(s,base,hash,now);return i?filled(i->name,amount):std::string();}
}
