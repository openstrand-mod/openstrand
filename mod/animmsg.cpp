#include "animmsg.h"
#include "wrapguard.h"
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::animmsg {
std::vector<uint8_t> encode(const std::vector<Event>& in){
    std::vector<uint8_t> o;const size_t from=in.size()>EventsMax?in.size()-EventsMax:0;
    for(size_t i=from;i<in.size();++i){const auto& e=in[i];o.push_back(uint8_t(e.kind));
        for(int b=0;b<4;++b)o.push_back(uint8_t(e.id>>(8*b)));o.push_back(uint8_t(e.node));o.push_back(uint8_t(e.node>>8));o.push_back(e.queued?1:0);}
    return o;}
std::vector<Event> decode(const std::vector<uint8_t>& b){
    std::vector<Event> out;
    if(b.size()%EventBytes||b.size()/EventBytes>EventsMax)return out;
    for(size_t i=0;i<b.size();i+=EventBytes){Event e;const uint8_t k=b[i];
#ifndef MUTANT_ANIMMSG_ANY_KIND
        if(k<1||k>3||b[i+7]>1)return {};
#endif
        e.kind=Kind(k);e.id=uint32_t(b[i+1])|uint32_t(b[i+2])<<8|uint32_t(b[i+3])<<16|uint32_t(b[i+4])<<24;
        e.node=uint16_t(b[i+5]|b[i+6]<<8);e.queued=b[i+7];out.push_back(e);}
    return out;}
namespace {
std::mutex lock_;std::set<uint64_t> watched_;std::map<uint64_t,std::vector<Event>> events_;std::atomic<uint64_t> recorded_{0};
using StateFn=void(*)(uint64_t,int32_t);using MsgFn=uint64_t(*)(uint64_t,uint32_t,uint8_t);using NodeFn=uint64_t(*)(uint64_t,uint32_t,uint32_t,uint8_t);
StateFn origState=nullptr;MsgFn origMsg=nullptr;NodeFn origNode=nullptr;bool installed_=false;
void record(uint64_t m,const Event& e){
    std::lock_guard<std::mutex> g(lock_);if(!watched_.count(m))return;
    auto& v=events_[m];if(v.size()>=EventsMax)v.erase(v.begin());v.push_back(e);++recorded_;}
void wrapState(uint64_t m,int32_t state){const wrapguard::Scope inside;if(state!=-1){Event e;e.kind=Kind::State;e.id=uint32_t(state);record(m,e);}origState(m,state);}
uint64_t wrapMsg(uint64_t m,uint32_t id,uint8_t queued){const wrapguard::Scope inside;Event e;e.kind=Kind::Message;e.id=id;e.queued=queued?1:0;record(m,e);return origMsg(m,id,queued);}
uint64_t wrapNode(uint64_t m,uint32_t id,uint32_t node,uint8_t queued){
    const wrapguard::Scope inside;
    if(id!=0xffffffffu&&uint16_t(node)!=0xffff){Event e;e.kind=Kind::NodeMessage;e.id=id;e.node=uint16_t(node);e.queued=queued?1:0;record(m,e);}
    return origNode(m,id,node,queued);}
}
bool installed(){return installed_;}
bool uninstall(uint64_t base,std::string& why){
#ifndef _WIN32
    (void)base;(void)why;return true;   // nothing is ever installed here
#else
    if(!installed_)return true;
    auto* slots=reinterpret_cast<uint64_t*>(base+0x3d09910);
    const struct {size_t at;uint64_t wrap,fn;} puts[]={{15,reinterpret_cast<uint64_t>(&wrapState),base+0x23999c0},{26,reinterpret_cast<uint64_t>(&wrapMsg),base+0x2399cb0},{27,reinterpret_cast<uint64_t>(&wrapNode),base+0x2399cf0}};
    for(const auto& p:puts)if(slots[p.at]!=p.wrap&&slots[p.at]!=p.fn){why="a slot of the animation manager's vtable holds another function than this module's wrap";return false;}
    DWORD old=0;void* page=&slots[15];const size_t span=sizeof(uint64_t)*13;
    if(!VirtualProtect(page,span,PAGE_READWRITE,&old)){why="VirtualProtect refused";return false;}
    for(const auto& p:puts)slots[p.at]=p.fn;
    DWORD back=0;VirtualProtect(page,span,old,&back);
    installed_=false;{std::lock_guard<std::mutex> g(lock_);watched_.clear();events_.clear();}
    return true;
#endif
}
bool install(uint64_t base,std::string& why){
#ifndef _WIN32
    (void)base;why="Windows only";return false;
#else
    if(installed_)return true;
    const uint64_t vt=base+0x3d09910;auto* slots=reinterpret_cast<uint64_t*>(vt);
    if(slots[15]!=base+0x23999c0||slots[26]!=base+0x2399cb0||slots[27]!=base+0x2399cf0){why="the animation manager's vtable is not the pinned build's";return false;}
    origState=reinterpret_cast<StateFn>(slots[15]);origMsg=reinterpret_cast<MsgFn>(slots[26]);origNode=reinterpret_cast<NodeFn>(slots[27]);
    DWORD old=0;void* page=&slots[15];const size_t span=sizeof(uint64_t)*13;
    if(!VirtualProtect(page,span,PAGE_READWRITE,&old)){why="VirtualProtect refused";return false;}
    slots[15]=reinterpret_cast<uint64_t>(&wrapState);slots[26]=reinterpret_cast<uint64_t>(&wrapMsg);slots[27]=reinterpret_cast<uint64_t>(&wrapNode);
    DWORD back=0;VirtualProtect(page,span,old,&back);
    installed_=true;return true;
#endif
}
void watch(const std::set<uint64_t>& managers){std::lock_guard<std::mutex> g(lock_);watched_=managers;
    for(auto it=events_.begin();it!=events_.end();)if(!watched_.count(it->first))it=events_.erase(it);else ++it;}
std::vector<Event> take(uint64_t m){std::lock_guard<std::mutex> g(lock_);auto it=events_.find(m);if(it==events_.end())return {};auto v=std::move(it->second);events_.erase(it);return v;}
unsigned replay(uint64_t m,const std::vector<Event>& v){
    if(!installed_||!m)return 0;unsigned n=0;
    for(const auto& e:v){switch(e.kind){
        case Kind::State:origState(m,int32_t(e.id));break;
        case Kind::Message:origMsg(m,e.id,1);break;              // queued: the network takes it at its own update
        case Kind::NodeMessage:origNode(m,e.id,e.node,1);break;}
        ++n;}
    return n;}
uint64_t recorded(){return recorded_.load();}
}
