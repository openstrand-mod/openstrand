#include "handin_gate.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
using namespace mod::handin;
namespace {
struct Fake {
    std::map<uint64_t,uint8_t> bytes;bool refuse=false;unsigned writes=0;
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    template<class T> void put(uint64_t at,T value){auto p=reinterpret_cast<uint8_t*>(&value);for(size_t i=0;i<sizeof value;++i)bytes[at+i]=p[i];}
    template<class T> T get(uint64_t at){T out{};assert(read(at,&out,sizeof out));return out;}
    bool read(uint64_t at,void* out,size_t n){auto p=static_cast<uint8_t*>(out);for(size_t i=0;i<n;++i){auto f=bytes.find(at+i);if(f==bytes.end())return false;p[i]=f->second;}return true;}
    Memory memory(){return {[this](uint64_t at,void* out,size_t n){return read(at,out,n);},
        [this](uint64_t at,const void* in,size_t n){if(refuse)return false;++writes;auto p=static_cast<const uint8_t*>(in);for(size_t i=0;i<n;++i)bytes[at+i]=p[i];return true;},
        [](uint64_t at,size_t){return at>=0x9000&&at<0xa000;}};}
    void batch(){zero(0x1000,0x18);put(0x1000,uint32_t(7));put(0x1008,uint32_t(1));put(0x1010,uint64_t(0x2000));
        zero(0x2000,0x50);put(0x2000,uint64_t(0x123));put(0x2008,uint64_t(0x8000));put(0x2010,uint32_t(2));put(0x2018,uint64_t(0x3000));
        zero(0x3000,0x30);put(0x3008,uint64_t(0x8000));put(0x3014,uint8_t(0));put(0x3017,uint8_t(1));put(0x302c,uint8_t(1));}
    void queue(uint32_t state=1,const std::vector<uint32_t>& commands={1}){zero(0x4000,0x38);put(0x4008,state);put(0x4010,uint32_t(1));
        put(0x4020,uint32_t(commands.size()));put(0x4028,uint64_t(0x5000));for(size_t i=0;i<commands.size();++i)put(0x5000+i*4,commands[i]);}
    void table(){for(unsigned i=0;i<Hook::Slots;++i)put(0x6000+i*8,uint64_t(0x9000+i));put(0x4000,uint64_t(0x6000));put(0x4018,uint64_t(0x4000));}
};
void readers(){
    Fake f;f.batch();auto m=f.memory();auto b=readBatch(m.read,0x1000);assert(b.known&&complete(b)&&b.groups.size()==1);
    f.put(0x100000+mod::game::UIHub::Slot,uint64_t(0x7000));f.put(0x7000,uint64_t(0x100000+mod::game::UIHub::Vtable));f.put(0x71c8,uint64_t(0x8000));
    f.put(0x8020,uint8_t(0));f.put(0x8178,uint64_t(0x4000));f.put(0x4030,uint64_t(0x8000));
    auto p=readPage(m.read,0x100000);assert(p.known&&p.owner==0x8000&&p.object==0x4000);
    f.put(0x4030,uint64_t(0x7000));assert(!readPage(m.read,0x100000).known);f.put(0x4030,uint64_t(0x8000));
    f.put(0x8020,uint8_t(1));p=readPage(m.read,0x100000);assert(p.known&&!p.object);f.put(0x8020,uint8_t(0));
    f.put(0x7000,uint64_t(0));assert(!readPage(m.read,0x100000).known);
    auto& g=b.groups[0];assert(g.order==0x123&&g.choice==Choice::Complete&&g.units.size()==2&&g.units[0].flags==1&&g.units[1].index==1);
    assert(summary(b).find("0:1")!=std::string::npos&&summary({})=="batch=unknown");
    f.put(0x204a,uint8_t(1));b=readBatch(m.read,0x1000);assert(b.known&&!complete(b));
    f.put(0x204a,uint8_t(2));assert(readBatch(m.read,0x1000).known&&!complete(readBatch(m.read,0x1000)));
    f.put(0x204a,uint8_t(3));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x1008,uint32_t(0));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x1008,uint32_t(MaxGroups+1));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x1010,uint64_t(-0x20));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x2010,uint32_t(65));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x3014,uint8_t(255));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x3017,uint8_t(8));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x3008,uint64_t(0));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.put(0x302c,uint8_t(0));assert(!readBatch(m.read,0x1000).known);
    f.batch();f.bytes.erase(0x302f);assert(!readBatch(m.read,0x1000).known);
    // Mixed orders are a batch. The complete group may follow a partial group.
    f.batch();f.put(0x1008,uint32_t(2));for(size_t i=0;i<0x50;++i)f.bytes[0x2050+i]=f.bytes[0x2000+i];
    f.put(0x2050,uint64_t(0x456));f.put(0x204a,uint8_t(1));b=readBatch(m.read,0x1000);assert(b.known&&complete(b));
    f.put(0x2050,uint64_t(0x123));assert(!readBatch(m.read,0x1000).known);
    f.queue();auto q=readQueue(m.read,0x4000);assert(q.known&&confirm(q,1)&&!confirm(q,2)&&!confirm(q,Back));
    f.queue(2,{2});q=readQueue(m.read,0x4000);assert(confirm(q,2)&&!confirm(q,1));
    f.put(0x4020,uint32_t(MaxCommands+1));assert(!readQueue(m.read,0x4000).known);
    f.queue(3);assert(!readQueue(m.read,0x4000).known);f.queue(1,{17});assert(!readQueue(m.read,0x4000).known);
}
void decisions(){
    Fake f;f.batch();auto m=f.memory();auto b=readBatch(m.read,0x1000);auto g=b.groups[0];
    mod::orders::Unit a,c;a.mission=c.mission=g.order;a.unit=0;c.unit=1;a.state=c.state=mod::orders::NotDelivered;
    assert(early(g,{0,1},{a,c},true)==Early::Yes);c.state=mod::orders::Delivered;assert(early(g,{0,1},{a,c},true)==Early::No);
    assert(early(g,{0,1},{a},true)==Early::Unknown);assert(early(g,{0,1},{a,c},false)==Early::Unknown);
    assert(early(g,{}, {a,c},true)==Early::Unknown);assert(early(g,{0,0},{a,c},true)==Early::Unknown);
    assert(early(g,{0,1},{a,c,c},true)==Early::Unknown);c.state=9;assert(early(g,{0,1},{a,c},true)==Early::Unknown);
    Gate gate;unsigned asks=0;Decide back=[&](const Batch&){++asks;return Verdict::Back;};
    f.queue(1,{1,1,14});auto q=readQueue(m.read,0x4000);auto r=gate.filter(m,q,b,back);
    assert(r.ok&&r.asked&&r.back&&asks==1&&f.get<uint32_t>(0x5000)==Back&&f.get<uint32_t>(0x5004)==Back&&f.get<uint32_t>(0x5008)==14);
    // A repeated observation of the same native gesture retains Back without consulting policy twice.
    r=gate.filter(m,q,b,back);assert(r.ok&&!r.asked&&r.back&&asks==1);
    auto empty=q;empty.commands.clear();gate.filter(m,empty,b,back);f.queue(2,{2});q=readQueue(m.read,0x4000);
    r=gate.filter(m,q,b,back);assert(r.back&&asks==2);
    // Model the two native acceptance branches: blocked queues never reach either hand-in result.
    bool handed=false;auto seen=readQueue(m.read,0x4000);for(auto command:seen.commands)if(confirm(seen,command))handed=true;assert(!handed);
    gate.reset();f.queue();q=readQueue(m.read,0x4000);auto unknown=b;unknown.known=false;
    r=gate.filter(m,q,unknown,back);assert(!r.asked&&!r.back&&f.get<uint32_t>(0x5000)==1&&asks==2);
    b.groups[0].choice=Choice::Partial;r=gate.filter(m,q,b,back);assert(!r.asked&&!r.back&&asks==2);
    b.groups[0].choice=Choice::Complete;r=gate.filter(m,q,b,[](const Batch&){return Verdict::Pass;});assert(r.asked&&!r.back&&f.get<uint32_t>(0x5000)==1);
    gate.reset();f.refuse=true;r=gate.filter(m,q,b,back);assert(!r.ok&&!r.back);f.refuse=false;
    Lab lab;assert(!lab.needed());assert(!lab.command("block 2 wrong\n","s")&&!lab.needed());
    assert(lab.command("trace on s\n","s")&&lab.needed()&&lab.decide(b)==Verdict::Pass);
    assert(lab.command("block 2 s\n","s"));assert(lab.decide(unknown)==Verdict::Pass&&lab.blocks==2);
    auto partial=b;partial.groups[0].choice=Choice::Partial;assert(lab.decide(partial)==Verdict::Pass&&lab.blocks==2);
    assert(lab.decide(b)==Verdict::Back&&lab.blocks==1);assert(lab.decide(b)==Verdict::Back&&!lab.blocks);
    assert(!lab.command("block -1 s","s")&&!lab.command("block 1001 s","s")&&!lab.command("trace on s extra","s"));
    assert(lab.command("state s","s")&&lab.command("trace off s","s")&&!lab.needed());lab.reset();assert(!lab.needed());
    assert(lab.command("block 3 s","s")&&lab.blocks==3);assert(lab.command("trace on s","s")&&!lab.blocks&&lab.decide(b)==Verdict::Pass);
}
void hooks(){
    Fake f;f.queue();f.table();auto m=f.memory();Hook h;
    auto install=[&]{return h.install(m,0x4000,0x6000,0x9001,0x9000,0x9991,0x9990);};
    assert(install()&&h.valid(m)&&h.original(Hook::Tick)==0x9001&&h.original(Hook::Delete)==0x9000);
    auto table=reinterpret_cast<const uint64_t*>(h.copy());assert(table[0]==0x9990&&table[1]==0x9991&&table[6]==0x9006);
    assert(f.get<uint64_t>(0x4018)==0x4000&&install());
    unsigned filtered=0,original=0;float value=0;
    auto filter=[&]{++filtered;return true;};auto call=[&](float dt){++original;value=dt;};
    assert(h.dispatch(0.375f,true,filter,call)&&filtered==1&&original==1&&value==0.375f);
    h.dispatch(0.5f,false,filter,call);assert(filtered==1&&original==2&&value==0.5f);
    assert(!h.dispatch(0.75f,true,[]{throw 1;return true;},call)&&original==3&&value==0.75f);
    h.dispatch(1,true,[&]{++filtered;h.dispatch(2,true,filter,call);return true;},call);assert(filtered==2&&original==5&&value==1);
    assert(h.restore(m)&&!h.object()&&f.get<uint64_t>(0x4000)==0x6000);
    f.put(0x4000,uint64_t(0x6100));assert(!install());f.table();
    f.put(0x6008,uint64_t(0x9002));assert(!install());f.table();f.put(0x6030,uint64_t(0x8000));assert(!install());f.table();
    assert(install());f.refuse=true;assert(!h.restore(m)&&h.object());f.refuse=false;assert(h.restore(m));
    assert(install());f.put(0x4000,uint64_t(0x7777));auto writes=f.writes;assert(h.restore(m)&&f.writes==writes&&f.get<uint64_t>(0x4000)==0x7777);
    f.table();assert(install());h.died(m);assert(!h.object()&&f.get<uint64_t>(0x4000)==0x6000);
    // Destructor restores before free. Shutdown never writes into the dead allocation or its replacement.
    f.bytes.erase(0x4000);writes=f.writes;assert(h.restore(m)&&f.writes==writes);
    f.table();assert(install());assert(h.restore(m));assert(install());assert(h.restore(m));
}
}
int main(){readers();decisions();hooks();std::cout<<"handin gate: readers, decisions, Back, press, lifetime, ABI passed\n";}
