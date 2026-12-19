#include "roads.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod::roads;
// Sparse game memory: 4 KiB pages made on first write, anything else unreadable.
struct Memory {
    std::map<uint64_t,std::array<uint8_t,4096>> pages;
    template<class T> void put(uint64_t a,T v){uint8_t b[sizeof v];std::memcpy(b,&v,sizeof v);for(size_t i=0;i<sizeof v;++i)pages[(a+i)>>12][(a+i)&4095]=b[i];}
    bool read(uint64_t a,void* out,size_t n) const {auto* o=static_cast<uint8_t*>(out);for(size_t i=0;i<n;++i){auto f=pages.find((a+i)>>12);if(f==pages.end())return false;o[i]=f->second[(a+i)&4095];}return true;}
    mod::discovery::Sampler sampler(uint64_t base) const {return mod::discovery::Sampler([this](uint64_t a,void* p,size_t n){return read(a,p,n);},base);}
};
static void share(Memory& m,uint64_t slot,uint32_t hash,int32_t paver,int32_t after,float factor){
    m.put<uint32_t>(slot,hash);m.put<int32_t>(slot+4,paver);m.put<int32_t>(slot+8,paver);m.put<int32_t>(slot+0xc,after);m.put<int32_t>(slot+0x10,3);m.put<float>(slot+0x14,factor);}
static void seen(Memory& m,uint64_t slot,uint32_t hash,int32_t paver,uint16_t kind,int64_t time,int64_t taken,int64_t last){
    m.put<uint32_t>(slot,hash);m.put<uint32_t>(slot+8,0x1234);m.put<int32_t>(slot+0x10,paver);m.put<uint16_t>(slot+0x14,kind);m.put<int64_t>(slot+0x18,time);m.put<int64_t>(slot+0x20,taken);m.put<int64_t>(slot+0x28,last);}
int main(){
    // The ledger (H = **(image+0x7c173b0)): the shares and the last totals answered, used slots only; a removed entry
    // leaves its old contents in an empty slot (hash 0), which is not a paver of the ledger.
    { Memory m;const uint64_t base=0x140000000,h=0x20000000,shares=0x21000000,last=0x22000000;
      m.put<uint64_t>(base+0x7c173b0,0x1f000000);m.put<uint64_t>(0x1f000000,h);
      m.put<uint64_t>(h+0x300,shares);m.put<int32_t>(h+0x308,3);m.put<int32_t>(h+0x30c,4);
      share(m,shares,0x80000011,2042,2041,0.02f);share(m,shares+0x18,0,2099,-1,0.5f);share(m,shares+0x30,0x80000022,2501,-1,0.4f);share(m,shares+0x48,0x80000033,2502,-1,std::nanf(""));
      m.put<uint64_t>(h+0x310,last);m.put<int32_t>(h+0x318,1);m.put<int32_t>(h+0x31c,2);
      seen(m,last,0x80000044,2042,2,1700000000,5,100);seen(m,last+0x30,0,2042,3,1700000000,0,999);
      auto s=m.sampler(base);auto l=readLedger(s,base);
      CHECK(l.read&&l.shares.size()==2&&l.shares.count(2042)&&l.shares.count(2501)&&!l.shares.count(2099)&&!l.shares.count(2502));
      CHECK(l.shares[2042].after==2041&&l.shares[2042].factor==0.02f&&l.shares[2501].after==-1);
      const std::pair<uint32_t,uint32_t> metals(2042,2);
      CHECK(l.seen.size()==1&&l.seen.count(metals)&&l.seen[metals].last==100&&l.seen[metals].taken==5&&l.seen[metals].time==1700000000);
      m.put<int32_t>(h+0x31c,3);CHECK(!readLedger(s,base).read);                           // a capacity that is no power of two
      m.put<int32_t>(h+0x31c,2);m.put<uint64_t>(h+0x310,0);m.put<int32_t>(h+0x318,0);
      auto none=readLedger(s,base);CHECK(none.read&&none.seen.empty()&&none.shares.size()==2);   // an empty map has no entries yet
      m.put<uint64_t>(0x1f000000,0);CHECK(!readLedger(s,base).read); }                      // no manager (not signed in yet)
    // All a paver holds as the ledger counts it: own, the entries at +0x228, others' and the online pending.
    { Memory m;const uint64_t p=0x30000000,list=0x31000000;Set out{};
      m.put<Set>(p+0x210,{100,0,0,0,0,0});m.put<Set>(p+0x248,{20,0,40,60,0,0});m.put<Set>(p+0x524,{0,0,5,0,0,0});
      m.put<int32_t>(p+0x228,1);m.put<uint64_t>(p+0x230,list);m.put<Set>(list+0x10,{1,0,1,1,0,0});
      auto s=m.sampler(0x140000000);CHECK(held(s,p,out)&&out==Set({121,0,46,61,0,0}));
      m.put<int32_t>(p+0x228,5000);CHECK(!held(s,p,out));m.put<int32_t>(p+0x228,100);CHECK(!held(s,p,out)); }   // nonsense, an unreadable entry
    // What the game would still take from others: round(need * share) less all the paver holds, in single precision.
    { const int32_t U=Unlimited;
      CHECK(room({980,0,2240,3360,0,0},{20,0,40,60,0,0},0.02f)==Set({0,U,5,7,U,U}));            // 19.6 -> 20, 44.8 -> 45, 67.2 -> 67
      CHECK(room({480,0,2480,2580,0,0},{192,0,990,1030,0,0},0.4f)==Set({0,U,2,2,U,U}));
      CHECK(room({3,0,0,0,0,0},{0,0,0,0,0,0},0.5f)==Set({2,U,U,U,U,U}));                        // 1.5 rounds up
      CHECK(room({980,0,2240,3360,0,0},{20,0,40,60,0,0},0.f)==Set({0,U,0,0,U,U}));
      CHECK(room({980,0,2240,3360,0,0},{20,0,40,60,0,0},0.4f,true)==Set({U,U,U,U,U,U})); }    // the paver's "no cap" byte
    // The level-up queue the Xbox app's build has only inlined (queueSteps): the object must be in the manager's list;
    // its id goes to the array's grown storage at [count], the count goes up, under the manager's lock.
    { Memory m;const uint64_t mgr=0x40000000,list=0x41000000,obj=0x42000000,other=0x43000000,store=0x44000000;
      m.put<int32_t>(mgr+mod::game::DSConstructionPointManager::ObjectCount,3);m.put<uint64_t>(mgr+mod::game::DSConstructionPointManager::Objects,list);
      m.put<uint64_t>(list,0);m.put<uint64_t>(list+8,0x45000000);m.put<uint64_t>(list+16,obj);
      m.put<int32_t>(obj+0x30,2042);m.put<int32_t>(other+0x30,77);
      m.put<int32_t>(mgr+QueueArray,2);m.put<int32_t>(mgr+QueueArray+4,2);m.put<uint64_t>(mgr+QueueArray+8,store);
      m.put<int32_t>(store,11);m.put<int32_t>(store+4,12);
      int locks=0,depth=0,grown=-1;
      QueueOps o;
      o.read=[&m](uint64_t a,void* p,size_t n){return m.read(a,p,n);};
      o.write=[&m](uint64_t a,const void* p,size_t n){for(size_t i=0;i<n;++i)m.put<uint8_t>(a+i,static_cast<const uint8_t*>(p)[i]);return true;};
      o.lock=[&](uint64_t l,bool enter){CHECK(l==mgr+QueueLock);if(enter){++locks;++depth;}else --depth;};
      o.grow=[&](uint64_t a,int32_t n){CHECK(a==mgr+QueueArray&&depth==1);grown=n;return store;};
      CHECK(queueSteps(o,mgr,obj)==2042&&grown==3&&locks==1&&depth==0);
      int32_t n=0,id=0;m.read(mgr+QueueArray,&n,4);m.read(store+8,&id,4);CHECK(n==3&&id==2042);
      CHECK(queueSteps(o,mgr,other)==-1&&locks==1);                       // not the manager's: nothing queued, no lock
      m.read(mgr+QueueArray,&n,4);CHECK(n==3);
      o.grow=[](uint64_t,int32_t){return uint64_t(0);};                     // no storage: the game still counts it
      CHECK(queueSteps(o,mgr,obj)==2042);m.read(mgr+QueueArray,&n,4);CHECK(n==4&&depth==0); }
    if(failures){std::fprintf(stderr,"road oracle: %d failures\n",failures);return 1;}
    std::puts("roads ok");return 0;
}
