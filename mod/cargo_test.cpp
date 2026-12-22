#include "cargo.h"
#include <cstdio>
#include <cstring>
#include <vector>
#define TEST_LABEL "cargo"
#include "../common/test_support.h"
using namespace mod::cargo;
int main(){
    {   // The record table: the first 511 records by default, every record the game scans when asked, in chunks;
        // the quick-scan mark reaches past the highest record in use.
        const uint64_t base=0x10000000,vt=0x77,manager=base+0x100;std::vector<unsigned char> mem(0x100+0x20+0x240*size_t(MaxRecords)+0x1000);
        auto put=[&](uint64_t a,uint64_t v){std::memcpy(mem.data()+(a-base),&v,8);};
        bool failChunks=false;
        mod::discovery::Sampler sm{[&](uint64_t a,void* o,size_t n){if((failChunks&&n>0x240)||a<base||a-base+n>mem.size())return false;std::memcpy(o,mem.data()+(a-base),n);return true;},base};
        put(manager,vt);for(unsigned i:{10u,600u,7000u}){uint64_t r=manager+0x20+0x240ull*i;put(r+0x28,0x1234);put(r+0xc8,1000+i);}
        put(manager+0x20+0x240ull*10+0xa0,101);
        float amount=137.5f;std::memcpy(mem.data()+(manager-base)+0x20+0x240ull*10+0x100,&amount,4);
        const uint64_t shared=manager+0x20+0x240ull*10;put(shared+0x20,uint32_t(InWorld)<<8|SharedKind);
        const float life[2]={0.75f,0.375f};std::memcpy(mem.data()+(shared-base)+0x30,life,8);
        const std::array<uint8_t,16> guid{{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15}};
        std::memcpy(mem.data()+(shared-base)+0xde,guid.data(),16);put(shared+0xf0,uint32_t(123));put(shared+0xf4,uint32_t(456));put(shared+0x88,uint32_t(789));put(shared+0x104,uint8_t(4));
        auto quick=readRecords(sm,manager,vt);CHECK(quick.size()==1&&quick[0].origin==guid&&quick[0].source==123&&quick[0].actorName==456&&quick[0].carrierName==789&&quick[0].type==4);CHECK(quick.size()==1&&quick[0].index==10);CHECK(quick[0].point==101);
        CHECK(quick[0].amount==137.5f);
        CHECK(kind(quick[0])==SharedKind&&quick[0].mission==0&&quick[0].life[0]==0.75f&&quick[0].life[1]==0.375f);
        auto full=readRecords(sm,manager,vt,MaxRecords);CHECK(full.size()==3&&full[1].index==600&&full[2].index==7000&&full[2].hash==8000);
        CHECK(scanLimit(full)==7065&&scanLimit(quick)==FirstRecords&&scanLimit({})==FirstRecords);
        CHECK(readRecords(sm,manager,0x78,MaxRecords).empty());   // wrong manager vtable: nothing
        {   // One read for every consumer (Snapshot): the ledger, the hand-over and the partner link within FreshMs share it;
            // the first read and one every fullMs are full scans, the others reach the full scan's mark (not record 7000).
            unsigned chunks=0;
            mod::discovery::Sampler counted{[&](uint64_t a,void* o,size_t n){if(n>=0x240)++chunks;return sm.read(a,o,n);},base};
            Snapshot snap;bool full=false;
            auto& a=snap.take(counted,manager,vt,1000,4000,&full);CHECK(a.size()==3&&full&&snap.reads()==1&&snap.limit()==7065);
            const unsigned firstChunks=chunks;CHECK(firstChunks>=1);
            snap.take(counted,manager,vt,1100,4000,&full);snap.take(counted,manager,vt,1199,4000,&full);
            CHECK(snap.reads()==1&&chunks==firstChunks&&full);   // the same copy, still the full one
            put(manager+0x20+0x240ull*7000+0x28,0);              // the record past the mark is freed: a quick read still sees it gone (7000 < 7065)
            auto& b=snap.take(counted,manager,vt,1250,4000,&full);CHECK(snap.reads()==2&&!full&&b.size()==2&&snap.fullReads()==1);
            put(manager+0x20+0x240ull*7100+0x28,0x1234);         // a record beyond the mark: only the next full scan finds it
            CHECK(snap.take(counted,manager,vt,1500,4000,&full).size()==2&&!full);
            CHECK(snap.take(counted,manager,vt,5000,4000,&full).size()==3&&full&&snap.fullReads()==2&&snap.limit()==7165);
            CHECK(snap.take(counted,manager+0x240,vt,5050,4000,&full).empty()&&full);   // another manager: read at once, in full
            put(manager+0x20+0x240ull*7100+0x28,0);put(manager+0x20+0x240ull*7000+0x28,0x1234);
        }
        {   // A shared crate with no hash of its own (made from an online mission) takes its item's (+0x34); a body (never shared) keeps 0.
            const uint64_t online=manager+0x20+0x240ull*11,gear=manager+0x20+0x240ull*12,def=manager+0x20+0x240ull*MaxRecords;
            put(online+0x28,def);put(online+0x20,uint32_t(OnPorter)<<8|SharedKind);put(gear+0x28,def);put(gear+0x20,uint32_t(OnPorter)<<8|KindBody);
            const uint32_t own=0x782598d;std::memcpy(mem.data()+(def-base)+0x34,&own,4);
            auto r=readRecords(sm,manager,vt);CHECK(r.size()==3&&r[1].index==11&&r[1].hash==own&&r[2].index==12&&r[2].hash==0);
            CHECK(r[0].hash==1010);   // a hash of its own is kept
            put(online+0x28,0);put(online+0x20,0);put(gear+0x28,0);put(gear+0x20,0);
        }
        { // MULE fields are read by the ordinary feature scan too (not only the research scan).
            const uint64_t mule=manager+0x20+0x240ull*10;
            uint32_t cat=4,actor=42,name=0xabc;std::memcpy(mem.data()+mule-base+0x104,&cat,4);
            std::memcpy(mem.data()+mule-base+0xf8,&actor,4);std::memcpy(mem.data()+mule-base+0xfc,&name,4);
            auto records=readRecords(sm,manager,vt);CHECK(records[0].type==4&&records[0].originActor==42&&records[0].originName==0xabc);
        }
        {   // A terminal's case: +c8 is the case's name, which no item has; it is shared and made by its list item's id. A ladder's
            // kind is 1 (live census 2026-12-07: PCCs, ladders and weapons are 1 or 2, only raw materials 7).
            const uint32_t name=0x421f0e4a,ladder=0x17012a15,known=0x770b6f70;
            const uint64_t box=manager+0x20+0x240ull*11,order=manager+0x20+0x240ull*12,def=manager+0x20+0x240ull*MaxRecords;
            std::memcpy(mem.data()+(def-base)+0x34,&ladder,4);
            auto at=[&](uint64_t r,uint32_t c8,uint64_t mission){put(r+0x28,def);put(r+0x20,uint32_t(OnPorter)<<8|1u);
                std::memcpy(mem.data()+(r-base)+0xc8,&c8,4);put(r+0xb0,mission);};
            at(box,name,0);at(order,name,0x78);
            CHECK(knownItem(name));   // no lookup yet: every id is known, +c8 kept as before
            auto r=readRecords(sm,manager,vt);CHECK(r.size()==3&&r[1].hash==name&&r[2].hash==name);
            setKnownItem([&](uint32_t id){return id==ladder||id==known||id==0x782598d;});
            CHECK(!knownItem(name)&&knownItem(ladder));
            r=readRecords(sm,manager,vt);
            CHECK(r.size()==3&&r[1].index==11&&r[1].hash==ladder);   // made by the ladder's id
            CHECK(r[2].index==12&&r[2].hash==name);                  // an order's case keeps its name (the order cargo creator's)
            CHECK(r[0].hash==1010);                                  // its item cannot be read: kept
            at(box,known,0);r=readRecords(sm,manager,vt);CHECK(r[1].hash==known);   // an id the game knows is kept
            {const uint64_t own=0x2000000000000123ull;put(box+0x18,own);at(box,known,own);r=readRecords(sm,manager,vt);CHECK(r[1].mission==0&&r[1].slot==own);   // a lost package with its own order: no order's
             at(box,known,own+1);r=readRecords(sm,manager,vt);CHECK(r[1].mission==own+1);put(box+0x18,uint64_t(0x77));at(box,known,0x77);r=readRecords(sm,manager,vt);CHECK(r[1].mission==0x77);put(box+0x18,uint64_t(0));at(box,known,0);r=readRecords(sm,manager,vt);}
            const uint32_t stranger=0x5555;std::memcpy(mem.data()+(def-base)+0x34,&stranger,4);
            at(box,name,0);r=readRecords(sm,manager,vt);CHECK(r[1].hash==name);      // neither known: +c8 kept (the guard refuses it)
            CHECK(makeId(0,ladder,true)==ladder&&makeId(name,ladder,false)==ladder&&makeId(name,ladder,true)==name);
            CHECK(makeId(name,0,false)==name&&makeId(known,ladder,false)==known);
            Refusals said;CHECK(said.tell(name)&&said.tell(name)&&!said.tell(name)&&said.tell(name)&&said.tell(ladder));
            setKnownItem(nullptr);CHECK(knownItem(name));
            put(box+0x28,0);put(box+0x20,0);put(box+0xb0,0);put(order+0x28,0);put(order+0x20,0);put(order+0xb0,0);
            std::memcpy(mem.data()+(def-base)+0x34,"\0\0\0\0",4);
        }
        failChunks=true;std::vector<unsigned> unreadable;
        auto recovered=readRecords(sm,manager,vt,FirstRecords,&unreadable);
        CHECK(recovered.size()==1&&recovered[0].amount==137.5f&&unreadable.empty()&&recovered[0].origin==guid); // research recovery reads it too
    }
    {   // An order's cases share the low half of their handle (the order's id) and differ in the unit above bit 48:
        // read from the table: handle, order, unit, the item's own hash, type,
        // flags and condition.
        const uint64_t base=0x10000000,vt=0x77,manager=base+0x100,items=base+0x80;std::vector<unsigned char> mem(0x100+0x20+0x240*600);
        auto put=[&](uint64_t a,uint64_t v,size_t n=8){std::memcpy(mem.data()+(a-base),&v,n);};
        mod::discovery::Sampler sm{[&](uint64_t a,void* o,size_t n){if(a<base||a-base+n>mem.size())return false;std::memcpy(o,mem.data()+(a-base),n);return true;},base};
        put(manager,vt);put(items+0x34,0xabc,4);
        put(manager+0x20+0x240*3+0x80,3,1);put(manager+0x20+0x240*3+0x84,131083,4);
        auto lay=[&](unsigned i,uint8_t unit,uint8_t where,double x){uint64_t r=manager+0x20+0x240ull*i;put(r+0x18,0x372d7ull|uint64_t(unit)<<48);put(r+0x28,items);
            put(r+0x20,uint32_t(where)<<8|1,4);put(r+0xc8,77,4);put(r+0xb0,0x372d7);put(r+0xdc,unit,1);put(r+0x104,2,1);put(r+0x204,0x280000,4);put(r+0x208,0x1002,4);
            float life[2]={900,450};std::memcpy(mem.data()+(r+0x30-base),life,8);double pos[3]={x,0,100};std::memcpy(mem.data()+(r+0x38-base),pos,24);};
        lay(3,0,InWorld,0.8);lay(4,1,InWorld,1.6);
        auto rs=readRecords(sm,manager,vt);CHECK(rs.size()==2&&rs[0].carrier==3&&rs[0].carrierId==131083&&rs[1].slot==(0x372d7ull|1ull<<48)&&rs[1].item==0xabc&&rs[1].type==2&&rs[1].flags==0x280000&&rs[1].flags2==0x1002&&rs[1].life[1]==450);
    }
    if(!failures)std::puts("cargo record table checks passed");
    return failures?1:0;
}
