#pragma once
// In-memory construction lists for the fake-world runtime test; never part of the player build.
#include "ziplines.h"
#include <algorithm>
namespace mod::ziplines {
struct Sandbox {
    std::vector<Zip> all;
    Zip* find(uint64_t record){for(auto& z:all)if(z.record==record)return &z;return nullptr;}
    static uint64_t record(unsigned slot){return 0x40000000ull+slot*0x1000;}
    void put(unsigned slot,const char* online,unsigned owner,unsigned level,double x,unsigned state){
        Zip z;z.record=record(slot);z.object=z.record-0x18;z.id=slot;z.online=online;z.owner=uint8_t(owner);
        z.type=owner==1?22:23;z.level=level;z.at={x,0,0};z.world=7;z.state=uint8_t(state);z.reach=350;z.linksRead=true;
        if(auto* old=find(z.record))*old=std::move(z);else all.push_back(std::move(z));
    }
    Api api(){return {
        [this](uint64_t from,uint64_t to){auto* a=find(from);if(!a||!find(to))return false;
            if(std::find(a->links.begin(),a->links.end(),to)!=a->links.end())return false;
            a->links.push_back(to);return true;},
        [this](uint64_t from,uint64_t to){auto* a=find(from);if(!a)return false;auto n=a->links.size();
            a->links.erase(std::remove(a->links.begin(),a->links.end(),to),a->links.end());return n!=a->links.size();}};}
    bool raise(uint64_t object,uint32_t level){auto* z=find(object+0x18);if(!z)return false;z->level=level;return true;}
};
}
