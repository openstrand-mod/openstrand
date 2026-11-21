#include "board.h"
#include "../world/json.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace mod::board;
struct Memory {
    std::map<uint64_t,uint8_t> bytes;
    template<class T>void put(uint64_t at,T v){for(size_t i=0;i<sizeof v;++i)bytes[at+i]=reinterpret_cast<uint8_t*>(&v)[i];}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t at,void* out,size_t n){for(size_t i=0;i<n;++i){auto f=bytes.find(at+i);if(f==bytes.end())return false;static_cast<uint8_t*>(out)[i]=f->second;}return true;},0x100000);}
};
int main(){
    Changes c;const std::string a="{\"orders\":[]}",b="{\"orders\":[1]}";
    assert(c.due(a,0));c.attempted(0);assert(!c.due(a,9999));assert(c.due(a,10000));c.accepted(a);assert(!c.due(a,50000));assert(c.due(b,50000));
    c.attempted(50000);assert(!c.due(b,59999)&&c.due(b,60000));
    Memory m;auto s=m.sampler();assert(!read(s,s.base));
    m.put<uint64_t>(s.base+0x7c0aff8,0x2000);m.put<uint64_t>(0x2108,0x3000);m.put<int32_t>(0x3000,2);m.put<uint64_t>(0x3008,0x4000);m.zero(0x4000,0x140);
    for(int i=0;i<2;++i){uint64_t rec=0x4000+i*0xa0,res=0x5000+i*0x1000;m.put<uint64_t>(rec,res);m.put<uint64_t>(rec+0x38,0xab+i);m.put<uint16_t>(rec+0x2c,i==0?4:1);m.put<uint8_t>(res+0x46,2);m.put<uint32_t>(res+0x40,12+i);}
    m.put<int32_t>(0x50c0,1);m.put<uint64_t>(0x50c8,0x7000);m.put<uint64_t>(0x7000,0x8000);m.put<int32_t>(0x8070,4);m.put<uint16_t>(0x8068,226);
    m.put<int32_t>(0x50d0,2);m.put<uint64_t>(0x50d8,0x9000);
    for(int i=0;i<2;++i){m.put<uint64_t>(0x9000+i*8,0xa000+i*0x100);m.put<uint64_t>(0xa020+i*0x100,0xb000+i*0x100);m.put<uint8_t>(0xb03e + i*0x100,1+i);}
    auto result=read(s,s.base);assert(result);auto v=json::parse(*result);assert(v.get("orders").items().size()==1);auto o=v.get("orders").items()[0];
    assert(o.get("id").string()=="ab"&&o.get("number").integer()==12&&o.get("cargo").integer()==2&&o.get("weight").string()=="M/L");assert(o.get("destination").string()=="terminal 4 (area 226)");assert(!o.get("premium").boolean()&&o.get("grade").string()=="unknown");
    auto answer=json::Value::object();answer.set("format",1);answer.set("on",true);auto players=json::Value::array();auto player=json::Value::object();player.set("name","Bob");player.set("orders",v.get("orders"));players.push(player);answer.set("players",players);
    auto l=lines(answer.dump());assert(l.size()==1&&l[0].find("Bob: order 12 to terminal 4")!=std::string::npos&&l[0].find("2 cargo, class M/L")!=std::string::npos);
    answer.set("on",false);assert(lines(answer.dump())[0]=="Delivery board is off on this server.");assert(lines("bad")[0].find("did not answer")!=std::string::npos);
    // Zero active orders is a valid clearing snapshot; an unreadable table is not.
    m.put<uint16_t>(0x402c,16);assert(json::parse(*read(s,s.base)).get("orders").items().empty());m.bytes.erase(0x3000);assert(!read(s,s.base));
    std::cout<<"board tests passed\n";
}
