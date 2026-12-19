#include "structures.h"
#include "image.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::structures {
namespace {
using M3=std::array<std::array<double,3>,3>;
M3 mul(const M3& a,const M3& b){M3 r{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)r[i][j]+=a[i][k]*b[k][j];return r;}
}
namespace {
// How many records to read from the top slot down: to the lowest slot of an object on the manager's list. The pool is
// filled from the top, so this is usually a small part of it; the whole pool when the list cannot be read or names
// anything that is not a pool slot.
unsigned window(const discovery::Sampler& s,uint64_t manager){
    int32_t count=0;uint64_t list=0;
    if(!s.read(manager+game::DSConstructionPointManager::ObjectCount,&count,4)||!s.read(manager+game::DSConstructionPointManager::Objects,&list,8)||count<0||count>int32_t(PoolSlots)||(count&&!list))return PoolSlots;
    if(!count)return 0;
    std::vector<uint64_t> objects(size_t(count),0);if(!s.read(list,objects.data(),objects.size()*8))return PoolSlots;
    unsigned lowest=PoolSlots;
    for(auto o:objects){
        if(o<manager+PoolBase)return PoolSlots;
        const uint64_t off=o-manager-PoolBase;if(off%Stride||off/Stride>=PoolSlots)return PoolSlots;
        lowest=std::min(lowest,unsigned(off/Stride));
    }
#ifndef MUTANT_STRUCTURE_WINDOW
    return PoolSlots-lowest;
#else
    return std::min(PoolSlots-lowest,MaxRecords);   // the old fixed window: slots below 2500 unseen
#endif
}
float f32(const uint8_t* b,size_t at){float v;std::memcpy(&v,b+at,4);return v;}
}
bool classPair(mod::ImageBase base,uint64_t imageSize,uint64_t first,uint64_t second){
    const auto inImage=[&](uint64_t p){return p>=base&&p<base.address()+imageSize;};
    if(!inImage(first))return false;
#ifdef MUTANT_STRUCTURE_PAIR_RAW
    return second==first+0x10;
#else
#ifndef MUTANT_STRUCTURE_PAIR_XBOX
    if(const auto* map=base.map();map&&map->name&&!std::strcmp(map->name,"xbox"))
        return inImage(second)&&second!=first&&!((first|second)&7);
#endif
    // The two are compared through the build map: the Epic copy's rain shelter has them 0x30 apart (live 2026-12-17), so
    // its records were not seen and it was built again and again.
    const uint64_t rva=first-base;return !mod::image::unmapped(rva)&&second-base==rva+0x10;
#endif
}
std::vector<Record> readTable(const discovery::Sampler& s,uint64_t manager,mod::ImageBase base,uint64_t imageSize){
    std::vector<Record> out;if(!manager)return out;
    // The used part of the pool in one guarded copy (readOnce, as the cargo records): record by record were two system
    // calls each, on the game thread. Structures change rarely and the sync waits for them to stand, so a record caught
    // mid-change is harmless. Falls back to record by record if the copy fails.
    const unsigned n=window(s,manager);if(!n)return out;
    std::vector<uint8_t> table(size_t(n)*Stride);
    bool whole=s.readOnce(manager+TableEnd-uint64_t(n)*Stride,table.data(),table.size());
    std::vector<uint8_t> one(RecordBytes);
    for(unsigned i=1;i<=n;++i){
        uint64_t at=manager+TableEnd-i*Stride;const uint8_t* block=one.data();
        if(whole)block=table.data()+size_t(n-i)*Stride;
        else if(!s.read(at,one.data(),one.size()))break;
        uint64_t q0,q1,q2;std::memcpy(&q0,block,8);std::memcpy(&q1,block+8,8);std::memcpy(&q2,block+16,8);
        // A record starts with two of its class's image pointers (+0, +10: classPair). +8 is usually 0, but a structure
        // whose menu the player opened keeps a pointer there afterwards (live 2026-11-14): requiring 0 lost the record, and
        // the sync took the structure for dismantled.
        const bool pair=classPair(base,imageSize,q0,q2);
#ifndef MUTANT_STRUCTURE_MENU
        (void)q1;if(!pair)continue;
#else
        if(!(q1==0&&pair))continue;
#endif
        Record r;std::memcpy(&r.id,block+0x18,4);r.type=block[0x1c];r.category=block[0x1d];r.state=block[0x1e];
        std::memcpy(r.at.position.data(),block+0x28,24);std::memcpy(r.at.rotation.data(),block+0x40,36);
        std::memcpy(&r.built,block+0x388,8);std::memcpy(&r.level,block+0x6c,4);r.object=at-0x18;std::memcpy(r.own.data(),block+0x1f8,24);
        r.kind=objectKind(r.type,block,RecordBytes);
        if(r.id)out.push_back(r);
    }
    return out;
}
std::optional<KindData> objectKind(uint8_t type,const uint8_t* record,size_t size){
    // Object offsets (the classes' request copies, vtable +0x50: 0x2d24530 rope, 0x2d1e940 bridge, 0x2cf54f0 chiral
    // bridge, 0x2cf5540 jump stand); the record starts 0x18 into the object.
    auto at=[](size_t object){return object-0x18;};
    if(!record||size<at(0x598))return std::nullopt;
    if(isRope(type))return KindData{f32(record,at(0x560)),f32(record,at(0x540)),f32(record,at(0x544)),f32(record,at(0x548))};
    if(type>=30&&type<=35)return KindData{0,f32(record,at(0x528)),0,0};
    if(type>=40&&type<=42)return KindData{0,f32(record,at(0x590)),0,0};
    if(type>=43&&type<=45)return KindData{0,f32(record,at(0x580)),0,0};
    return std::nullopt;
}
std::array<float,9> rotation(double yaw,double pitch,double roll){
    double cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch),cr=std::cos(roll),sr=std::sin(roll);
    M3 z{{{cy,-sy,0},{sy,cy,0},{0,0,1}}},x{{{1,0,0},{0,cp,-sp},{0,sp,cp}}},y{{{cr,0,sr},{0,1,0},{-sr,0,cr}}};
    auto m=mul(mul(z,x),y);std::array<float,9> r{};
    for(int row=0;row<3;++row)for(int k=0;k<3;++k)r[row*3+k]=float(m[k][row]);   // rows: images of right, forward, up
    return r;
}
}

