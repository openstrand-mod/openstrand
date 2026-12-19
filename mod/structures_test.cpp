#include "structures.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../common/test_support.h"
using namespace mod::structures;
constexpr double Pi=3.14159265358979323846;
int main(){
    {   // The construction table, read in one copy, and record by record when the one copy is not possible:
        // the same structures either way. Records count back from TableEnd; a record is three image-pointer words.
        const uint64_t base=0x140000000,image=0x8000000,manager=0x20000000;
        for(bool short_:{false,true}){
            uint64_t lo=manager+TableEnd-uint64_t(MaxRecords)*Stride;std::vector<unsigned char> mem(size_t(MaxRecords)*Stride);
            auto rec=[&](unsigned i,uint32_t id,uint8_t type,uint64_t z=0){uint64_t at=manager+TableEnd-i*Stride-lo;uint64_t q0=base+0x3000000,q2=q0+0x10;
                std::memcpy(&mem[at],&q0,8);std::memcpy(&mem[at+8],&z,8);std::memcpy(&mem[at+16],&q2,8);std::memcpy(&mem[at+0x18],&id,4);mem[at+0x1c]=type;mem[at+0x1e]=2;
                double p[3]={1,2,3};std::memcpy(&mem[at+0x28],p,24);};
            rec(1,700,25);rec(5,701,26);
            // A structure whose menu was opened keeps a pointer at +8 (live 2026-11-14): still a record.
            rec(9,702,6,0x52c234b4300ull);
            // short_: memory ends 100 records before the table start, so the one copy fails and the loop reads what it can.
            uint64_t from=short_?lo+100ull*Stride:lo;
            mod::discovery::Sampler sm{[&](uint64_t a,void* o,size_t n){if(a<from||a+n>lo+mem.size())return false;std::memcpy(o,&mem[a-lo],n);return true;},base};
            auto t=readTable(sm,manager,base,image);
            CHECK(t.size()==3&&t[0].id==700&&t[0].type==25&&t[1].id==701&&t[1].at.position[1]==2&&t[2].id==702);
        }
    }
    {   // The whole pool, not a window of its top 640 slots (3140 slots; a late save uses slots below 2500): the read
        // goes down to the lowest slot on the manager's object list, in one copy. Fake memory holds the pool, the list
        // count and pointer, and the list.
        const uint64_t base=0x140000000,image=0x8000000,manager=0x20000000,list=0x30000000;
        const uint64_t lo=manager+PoolBase;std::vector<unsigned char> pool(size_t(PoolSlots)*Stride+0x18);   // to the end of the top record's stride
        std::vector<uint64_t> objects;
        auto put=[&](unsigned slot,uint32_t id,uint8_t type){uint64_t object=manager+PoolBase+uint64_t(slot)*Stride,r=object+0x18-lo;
            uint64_t q0=base+0x3000000,q2=q0+0x10;std::memcpy(&pool[r],&q0,8);std::memcpy(&pool[r+16],&q2,8);std::memcpy(&pool[r+0x18],&id,4);pool[r+0x1c]=type;pool[r+0x1e]=2;objects.push_back(object);};
        put(PoolSlots-1,10001,25);put(2600,10002,28);put(7,100003,32);put(0,100004,26);
        // The rope's line and the bridge's angle as their objects hold them (object +0x560 length, +0x540 direction;
        // a bridge's angle at +0x528).
        { uint64_t r=manager+PoolBase+2600ull*Stride-lo;float line[4]={24.5f,-.5f,0,-.8660254f};std::memcpy(&pool[r+0x560],&line[0],4);std::memcpy(&pool[r+0x540],&line[1],12);
          uint64_t b=manager+PoolBase+7ull*Stride-lo;float a=-.1745f;std::memcpy(&pool[b+0x528],&a,4); }
        int32_t count=int32_t(objects.size());
        auto reader=[&](uint64_t a,void* o,size_t n){
            if(a==manager+mod::game::DSConstructionPointManager::ObjectCount&&n==4){std::memcpy(o,&count,4);return true;}
            if(a==manager+mod::game::DSConstructionPointManager::Objects&&n==8){std::memcpy(o,&list,8);return true;}
            if(a>=lo&&a+n<=lo+pool.size()){std::memcpy(o,&pool[a-lo],n);return true;}
            if(a>=list&&a+n<=list+objects.size()*8){std::memcpy(o,reinterpret_cast<unsigned char*>(objects.data())+(a-list),n);return true;}
            return false;};
        mod::discovery::Sampler sm{reader,base};
        auto t=readTable(sm,manager,base,image);
        CHECK(t.size()==4&&t[0].id==10001&&t[1].id==10002&&t[2].id==100003&&t[3].id==100004);
        if(t.size()==4){
            CHECK(t[3].object==manager+PoolBase&&t[0].object==manager+PoolBase+uint64_t(PoolSlots-1)*Stride);
            CHECK(t[1].kind&&std::fabs((*t[1].kind)[0]-24.5f)<1e-6&&std::fabs((*t[1].kind)[1]+.5f)<1e-6&&std::fabs((*t[1].kind)[3]+.8660254f)<1e-6);
            CHECK(t[2].kind&&std::fabs((*t[2].kind)[1]+.1745f)<1e-6&&!t[0].kind&&!t[3].kind);}
        // Only what the list uses is copied: with the lowest object at slot 2600, nothing below it is read.
        objects={manager+PoolBase+uint64_t(PoolSlots-1)*Stride,manager+PoolBase+2600ull*Stride};count=2;
        uint64_t lowest=~0ull;mod::discovery::Sampler watch{[&](uint64_t a,void* o,size_t n){if(a>=lo&&a<lowest)lowest=a;return reader(a,o,n);},base};
        t=readTable(watch,manager,base,image);CHECK(t.size()==2&&lowest==manager+PoolBase+2600ull*Stride+0x18);
        // An empty list: no structures. A list naming something that is not a pool slot: the whole pool.
        count=0;CHECK(readTable(sm,manager,base,image).empty());
        objects={manager+PoolBase+5,manager+PoolBase+7ull*Stride};count=2;CHECK(readTable(sm,manager,base,image).size()==4);
    }
    {   // Another build (a build map): a record's two class pointers are compared through the map. The Epic copy keeps
        // the rain shelter's second pointer 0x30 after its first (live 2026-12-17); in the pinned build it is 0x10 after.
        static const mod::image::Run runs[]={{0x3000000,0x3000000,0x8},{0x3000010,0x3000030,0x10}};
        static const mod::image::Map map{"test","00",runs,2};
        const uint64_t at=0x140000000,image=0x8000000,manager=0x20000000;
        const mod::image::Base base(at,&map);
        uint64_t lo=manager+TableEnd-uint64_t(MaxRecords)*Stride;std::vector<unsigned char> mem(size_t(MaxRecords)*Stride);
        auto rec=[&](unsigned i,uint32_t id,uint64_t q2){uint64_t r=manager+TableEnd-i*Stride-lo,q0=at+0x3000000;
            std::memcpy(&mem[r],&q0,8);std::memcpy(&mem[r+16],&q2,8);std::memcpy(&mem[r+0x18],&id,4);mem[r+0x1c]=19;mem[r+0x1e]=2;};
        rec(1,900,at+0x3000030);   // the shelter as the Epic copy holds it: the pinned build's +0x10 through the map
        rec(2,901,at+0x3000010);   // 0x10 after in this image: no class pair here (that place has no pinned RVA)
        mod::discovery::Sampler sm{[&](uint64_t a,void* o,size_t n){if(a<lo||a+n>lo+mem.size())return false;std::memcpy(o,&mem[a-lo],n);return true;},at};
        auto t=readTable(sm,manager,base,image);
        CHECK(t.size()==1&&t[0].id==900);
    }
    {   // The Xbox app's build: each class has its two tables at a distance of its own, and the map names few of them
        // (live 2026-12-19). A slot whose words are not two places in the image is free, whatever id it still holds.
        static const mod::image::Run runs[]={{0x3000000,0x3100000,0x8},{0x3000010,0x3100010,0x8}};
        static const mod::image::Map xbox{"xbox","00",runs,2},other{"other","00",runs,2};
        const uint64_t at=0x140000000,image=0x8000000;
        const mod::image::Base base(at,&xbox);
        CHECK(classPair(base,image,at+0x44c5960,at+0x44c55e0)&&classPair(base,image,at+0x44c9cc0,at+0x44ca038));   // shelter -0x380, bridge +0x378
        CHECK(classPair(base,image,at+0x3100000,at+0x3100010)&&classPair(base,image,at+0x3100000,at+0x3200000));   // a class the map does name
        CHECK(!classPair(base,image,at+0x44c5960,0)&&!classPair(base,image,0,at+0x44c55e0)&&!classPair(base,image,at+0x44c5960,at+image));
        CHECK(!classPair(base,image,at+0x44c5960,at+0x44c5960)&&!classPair(base,image,at+0x44c5960,at+0x44c55e4)&&!classPair(base,image,0x7a5000000000,0x7a5000000010));
        // Every other build keeps the strict rule.
        const mod::image::Base strict(at,&other),pinned(at,nullptr);
        CHECK(!classPair(strict,image,at+0x44c5960,at+0x44c55e0)&&classPair(strict,image,at+0x3100000,at+0x3100010));
        CHECK(!classPair(pinned,image,at+0x44c5960,at+0x44c55e0)&&classPair(pinned,image,at+0x44c5960,at+0x44c5970));
    }
    // The porter's matrix (live: rows -0.819,0.574,0 / -0.574,-0.819,0 / 0,0,1) is yaw 145 degrees.
    { auto r=rotation(145*Pi/180,0,0);CHECK(std::fabs(r[0]+.81915)<1e-4&&std::fabs(r[1]-.57358)<1e-4&&std::fabs(r[3]+.57358)<1e-4&&std::fabs(r[4]+.81915)<1e-4&&std::fabs(r[8]-1)<1e-6); }
    if(!failures)std::puts("structure table and rotation checks passed");
    return failures?1:0;
}
