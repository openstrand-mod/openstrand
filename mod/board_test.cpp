#include "board.h"
#include "../world/json.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include "../common/test_support.h"
using namespace mod::board;
struct Memory : testsup::Memory {
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler(reader(),0x100000);}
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
    {   // Each order once, with all who are on it; what only he himself is on is left out.
        const auto one=[](const char* id,int number,int cargo,bool premium){auto o=json::Value::object();o.set("id",id);o.set("number",number);o.set("destination","unknown");o.set("cargo",cargo);o.set("weight","unknown");o.set("premium",premium);o.set("grade","unknown");return o;};
        const auto player=[](const char* id,const char* name,std::vector<json::Value> v){auto p=json::Value::object();p.set("id",id);p.set("name",name);auto l=json::Value::array();for(auto& o:v)l.push(o);p.set("orders",l);return p;};
        auto v=json::Value::object();v.set("format",1);v.set("on",true);v.set("self","1");auto all=json::Value::array();
        all.push(player("1","Me",{one("26",38,9,false),one("d3",211,3,false)}));all.push(player("2","Bea",{one("26",38,9,true)}));all.push(player("3","Cid",{one("26",38,9,false),one("ff",-1,-1,false)}));v.set("players",all);
        const auto o=orders(v.dump());assert(o.size()==2&&o[0].mission==38&&o[0].number==38&&o[0].cargo==9&&o[0].mine&&o[0].premium&&o[0].who==(std::vector<std::string>{"Bea","Cid"})&&o[1].mission==255&&!o[1].mine&&o[1].who.size()==1);
        v.set("on",false);assert(orders(v.dump()).empty()&&orders("bad").empty()&&orders("").empty());}
    answer.set("on",false);assert(lines(answer.dump())[0]=="Delivery board is off on this server.");assert(lines("bad")[0].find("did not answer")!=std::string::npos);
    // Zero active orders is a valid clearing snapshot; an unreadable table is not.
    m.put<uint16_t>(0x402c,16);assert(json::parse(*read(s,s.base)).get("orders").items().empty());m.bytes.erase(0x3000);assert(!read(s,s.base));
    std::cout<<"board tests passed\n";
}
