// The optional ENEMIES sample (host -> guest, unreliable): the wire parser and the sender's refusals, with a mutant for
// the range guard, and random samples round-tripped.
#include "../core.h"
#include "coopfuzz/net.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include "../../common/test_support.h"
using namespace ds;
namespace {
Protection protection;
EnemyPoses poses(unsigned n,double x=10){EnemyPoses e;e.count=uint8_t(n);for(unsigned i=0;i<n;++i)e.poses[i]={uint64_t(100+i),{x+i,-2000.25,300.5},-1.5+0.1*i,uint8_t(i&3)};return e;}
// A sample with one field rewritten after encoding (the checksum recomputed by encoding a legal one is not enough:
// the bytes are patched and the checksum redone here, as a hostile or broken sender would).
uint32_t fnv(const std::vector<uint8_t>& b){uint32_t h=2166136261u;for(size_t i=0;i<b.size();++i){h^=(i>=120&&i<124)?0:b[i];h*=16777619u;}return h;}
std::vector<uint8_t> patched(std::vector<uint8_t> b,size_t at,std::initializer_list<uint8_t> bytes){size_t i=at;for(auto v:bytes)b[i++]=v;uint32_t c=fnv(b);for(int k=0;k<4;++k)b[120+size_t(k)]=uint8_t(c>>(8*k));return b;}
void parser() {
    Packet p;p.kind=Kind::Enemies;p.sequence=1;p.enemies=poses(EnemyPosesMax);Packet q;
    auto wire=encodeEnemies(p);check_msg(wire.size()==WireSize+1+EnemyPoseBytes*EnemyPosesMax,"enemies_size");
    check_msg(decode(wire.data(),wire.size(),q)==Error::None&&q.kind==Kind::Enemies&&q.enemies.count==EnemyPosesMax,"enemies_roundtrip");
    for(size_t i=0;i<q.enemies.count;++i){auto& a=p.enemies.poses[i];auto& b=q.enemies.poses[i];
        check_msg(a.key==b.key&&a.flags==b.flags&&std::abs(a.heading-b.heading)<1e-3,"enemies_roundtrip_fields");
        for(int k=0;k<3;++k)check_msg(std::abs(a.position[size_t(k)]-b.position[size_t(k)])<=0.005+1e-9,"enemies_roundtrip_position");}
    { Packet none=p;none.enemies=poses(0);auto b=encodeEnemies(none);check_msg(b.size()==WireSize+1&&decode(b.data(),b.size(),q)==Error::None&&q.enemies.count==0,"enemies_empty"); }
    // Every field out of its range is refused: key zero, key order, key too wide, a flag bit, a position, the count.
    size_t first=WireSize+1,second=first+EnemyPoseBytes;
    auto refused=[&](std::vector<uint8_t> b,Error want){return decodeForTest(b.data(),b.size(),q,protection)==want;};
    check_msg(refused(patched(wire,first,{0,0,0,0,0,0,0}),Error::Range),"enemiesRange");
    check_msg(refused(patched(wire,second,{100,0,0,0,0,0,0}),Error::Range),"enemiesRange");                    // the same key twice
    check_msg(refused(patched(wire,first+6,{0x10}),Error::Range),"enemiesRange");                             // above 2^52
    check_msg(refused(patched(wire,first+21,{16}),Error::Range),"enemiesRange");
    check_msg(refused(patched(wire,first+7,{0x81,0x96,0x98,0x00}),Error::Range),"enemiesRange");              // 100000.01 m
    check_msg(refused(patched(wire,first+19,{0x00,0x80}),Error::Range),"enemiesRange");
    check_msg(refused(patched(wire,WireSize,{uint8_t(EnemyPosesMax+1)}),Error::Length),"enemies_count");
    check_msg(refused(patched(wire,WireSize,{uint8_t(EnemyPosesMax-1)}),Error::Length),"enemies_count_short");
    { auto b=wire;b.pop_back();b[8]=uint8_t(b.size());b[9]=uint8_t(b.size()>>8);check_msg(refused(patched(b,WireSize,{uint8_t(EnemyPosesMax)}),Error::Length),"enemies_truncated"); }
    check_msg(refused(patched(wire,96,{1}),Error::Reserved),"enemies_reserved");
    // The sender refuses what the wire cannot carry.
    auto throws=[&](EnemyPoses e){Packet x=p;x.enemies=e;try{encodeEnemies(x);}catch(const std::invalid_argument&){return true;}return false;};
    { auto e=poses(2);e.poses[1].key=e.poses[0].key;check_msg(throws(e),"enemies_encode_order"); }
    { auto e=poses(1);e.poses[0].position[2]=std::nan("");check_msg(throws(e),"enemies_encode_nan"); }
    { auto e=poses(1);e.poses[0].position[0]=1e6;check_msg(throws(e),"enemies_encode_far"); }
    { auto e=poses(1);e.poses[0].flags=16;check_msg(throws(e),"enemies_encode_flags"); }
    { auto e=poses(1);e.poses[0].key=EnemyKeyMax+1;check_msg(throws(e),"enemies_encode_key"); }
    { auto e=poses(1);e.count=EnemyPosesMax+1;check_msg(throws(e),"enemies_encode_count"); }
}
// Random samples (up to the most poses, keys increasing, positions to the centimetre) survive encode and decode.
void roundtrips() {
    for(uint64_t seed=1;seed<=2000;++seed){
        coopfuzz::Rng rng(seed*104729);Packet p;p.kind=Kind::Enemies;p.sequence=uint32_t(seed);p.stamp=seed*25;
        unsigned n=rng.u32()%(EnemyPosesMax+1);uint64_t key=0;p.enemies.count=uint8_t(n);
        for(unsigned i=0;i<n;++i){key+=1+rng.u32()%1000000;auto& e=p.enemies.poses[i];e.key=key;e.flags=uint8_t(rng.u32()&EnemyFlagMask);
            for(auto& v:e.position){v=(double(rng.u32()%20000001)-10000000.)/100.;}e.heading=(double(rng.u32()%62801)-31400.)/10000.;}
        auto w=encodeEnemies(p);Packet q;
        check_msg(w.size()==WireSize+1+EnemyPoseBytes*n&&decode(w.data(),w.size(),q)==Error::None&&q.enemies.count==n&&q.sequence==p.sequence&&q.stamp==p.stamp,"enemies_fuzz_roundtrip");
        for(unsigned i=0;i<n;++i){auto& a=p.enemies.poses[i];auto& b=q.enemies.poses[i];
            check_msg(a.key==b.key&&a.flags==b.flags&&std::abs(a.heading-b.heading)<1e-3,"enemies_fuzz_fields");
            for(size_t k=0;k<3;++k)check_msg(std::abs(a.position[k]-b.position[k])<=0.005+1e-9,"enemies_fuzz_position");
            if(i)check_msg(b.key>q.enemies.poses[i-1].key,"enemies_fuzz_keys");}
    }
    std::puts("enemies round trips: 2000 random samples");
}
}
int main(int argc,char** argv){
    std::string mutant=argc>1?argv[1]:"";
#define MUTATE(name) if(mutant==#name)protection.name=false
    MUTATE(enemiesRange);
#undef MUTATE
    parser();if(mutant.empty()&&!failures)roundtrips();
    std::printf("enemies core failures=%u\n",failures);return failures?1:0;
}
