// Map markers (marker.h): the mod's position fingerprint, the key edge and the user-marker records read from raw memory.
#include "marker.h"
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace mod::marker;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"marker oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
int main(){
    // Fingerprint: every mod position is stamped, within 2 cm of the goal; ordinary positions are not.
    { for(double x=-9000;x<9000;x+=137.37)for(double y:{-4321.123,-0.4,0.0,0.9,1234.5678}){auto s=stamp({x,y,5});
          CHECK(stamped(s));CHECK(std::abs(s[0]-x)<0.1&&std::abs(s[1]-y)<0.1&&std::abs(s[2]-5)<0.01);}
      unsigned hits=0;for(int i=0;i<200000;++i){float x=float(-5000+i*0.04999123),y=float(3000-i*0.03311);hits+=stamped({x,y,float(i%97)});}
      CHECK(hits<=5); }   // expected 200000 / 2^18, below one
    // Key: one ping per press, not per frame held, and not more than once a second.
    { KeyEdge k;unsigned n=0;for(uint64_t t=0;t<500;t+=16)n+=k.pressed(true,t);CHECK(n==1);
      n+=k.pressed(false,600);n+=k.pressed(true,700);CHECK(n==1);n+=k.pressed(false,800);n+=k.pressed(true,1100);CHECK(n==2); }
    // readRecords on raw memory: the manager pointer, the block at +0x5ef8 and 50 records of 0x50 bytes.
    { std::vector<uint8_t> mem(0x10000);uint64_t base=0x400000;
      auto put=[&](uint64_t a,const void* v,size_t n){std::memcpy(mem.data()+(a-base),v,n);};
      uint64_t slot=base+0x10,manager=base+0x100,block=base+0x7000;put(slot,&manager,8);put(manager+0x5ef8-0x0,&block,8);
      mod::discovery::Sampler s([&](uint64_t a,void* p,size_t n){if(a<base||a+n>base+mem.size())return false;std::memcpy(p,mem.data()+(a-base),n);return true;},base);
      CHECK(readRecords(s,slot).empty());   // marker types not 6: refused
      for(unsigned i=0;i<Records;++i)mem[(block-base)+i*RecordSize+0x2d]=UserMarkerType;
      uint8_t* r=mem.data()+(block-base)+7*RecordSize;r[0x2c]=1;float p[3]{1.5f,2.5f,3.5f};std::memcpy(r+0x10,p,12);uint64_t id=42;std::memcpy(r+0x20,&id,8);r[0x4c]=4;r[0x4d]=0;
      auto rs=readRecords(s,slot);CHECK(rs.size()==Records&&rs[7].used&&rs[7].id==42&&rs[7].group==4&&rs[7].position[1]==2.5f&&!rs[6].used);
      r[0x4c]=9;CHECK(readRecords(s,slot).empty());   // impossible group: refused
      manager=0;put(slot,&manager,8);CHECK(readRecords(s,slot).empty()); }
    if(failures)return 1;
    std::puts("marker tests passed");
}
