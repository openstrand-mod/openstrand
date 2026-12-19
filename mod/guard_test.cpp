#include "guard_win.h"
#include <cstdio>
#include <memory>
#include "fakexbox.h"
#include "../common/test_support.h"
using namespace mod::guard;
int main(){
    const uint64_t image=0x7ff700000000ull,end=image+0x8200000,site=image+0x22bdf1a;
    const Places pinned=places(mod::ImageBase(image,nullptr)),none{};
    CHECK(pinned.image==image&&pinned.call==site&&!pinned.xbox&&!places(mod::ImageBase{}).image);
    CHECK(matches(0xc0000005u,8,0,0,site,site,image,end));                       // execute fault at zero, returning to the call site
    CHECK(matches(0xc0000005u,8,0x625bdbbd590ull,0x625bdbbd590ull,site,site,image,end));   // the freed callback's garbage
    CHECK(!matches(0xc0000005u,8,image+0x1000,image+0x1000,site,site,image,end));          // code of the game: not this
    CHECK(!matches(0xc0000005u,8,0,0,site+1,site,image,end));              // another caller
    CHECK(!matches(0xc0000005u,0,0,0,site,site,image,end));                // a read fault
    CHECK(!matches(0xc0000005u,8,0x10,0,site,site,image,end));             // a fault further in, not at the called address
    CHECK(!matches(0xc0000005u,8,0,0x1234,site,site,image,end));           // not at the called address
    CHECK(!matches(0x80000003u,8,0,0,site,site,image,end));                // another exception
    CHECK(!matches(0xc0000005u,8,0,0,site,0,image,end));                   // not installed
    CHECK(abandonsQueue(image+0x237e2b0,pinned)&&!abandonsQueue(image+0x23db434,pinned)&&!abandonsQueue(image+0x237e2b0,none));
    CHECK(walkFault(0xc0000005u,0,0,image+0x237e2c8,0x1234,pinned,end)==0);            // the payload call's read of zero
    CHECK(walkFault(0xc0000005u,0,0x10,image+0x237e267,0x1234,pinned,end)==0&&walkFault(0xc0000005u,1,0,image+0x237e2b0,0,pinned,end)==0);
    CHECK(walkFault(0xc0000005u,8,0x625bdbbd590ull,0x625bdbbd590ull,image+0x237e2ca,pinned,end)==8&&walkFault(0xc0000005u,8,0,0,image+0x237e2c6,pinned,end)==8);
    CHECK(walkFault(0xc0000005u,0,0,image+0x237e2d2,0,pinned,end)<0&&walkFault(0xc0000005u,0,0,image+0x237e260,0,pinned,end)<0);   // outside the loop
    CHECK(walkFault(0xc0000005u,8,image+0x5000,image+0x5000,image+0x237e2ca,pinned,end)<0);   // a fault in the game's own code
    CHECK(walkFault(0xc0000005u,8,0x40131986450ull,0x40131986450ull,image+0x237e2b0,pinned,end)==8&&walkFault(0xc0000005u,8,0,0,image+0x237e2b4,pinned,end)<0&&walkFault(0x80000003u,0,0,image+0x237e2c8,0,pinned,end)<0&&walkFault(0xc0000005u,0,0,image+0x237e2c8,0,none,0)<0);
    CHECK(inWalk(image+0x237e267,pinned)&&inWalk(image+0x237e2d1,pinned)&&!inWalk(image+0x237e2d2,pinned)&&!inWalk(image+0x237e24a,pinned)&&!inWalk(image+0x237e267,none));
    CHECK(nearWalk(image+0x22bdef0,pinned)&&nearWalk(image+0x237e2b0,pinned)&&!nearWalk(image+0x22bdf30,pinned)&&!nearWalk(image+0x1000,pinned));
    CHECK(holdsEntityLock(image+0x237c47d,0x9000,pinned)&&holdsEntityLock(image+0x237c469,0x9000,pinned)&&!holdsEntityLock(image+0x237c47d,0,pinned)
          &&!holdsEntityLock(image+0x237c460,0x9000,pinned)&&!holdsEntityLock(image+0x237c6bc,0x9000,pinned)&&!holdsEntityLock(image+0x237c47d,0x9000,none));
    // The culling job's read of a drawable that left the tree: only those instructions, only with the null they
    // fault on; resumes at the function's epilogue.
    { const uint64_t base=0x7ff700000000ull,out=base+0x1d5cc09;
      CHECK(cullResume(0xc0000005u,0,base+0x1d5cb8a,0,3,pinned)==out);
      CHECK(cullResume(0xc0000005u,0,base+0x1d5cb94,0x1234,0,pinned)==out&&cullResume(0xc0000005u,0,base+0x1d5cb9a,0x1234,0,pinned)==out);
      CHECK(!cullResume(0xc0000005u,0,base+0x1d5cb8a,0x10,3,pinned));        // not the null leaf
      CHECK(!cullResume(0xc0000005u,0,base+0x1d5cb94,0,0x40,pinned));        // a block that is there
      CHECK(!cullResume(0xc0000005u,0,base+0x1d5cb8d,0,0,pinned));           // another instruction
      CHECK(!cullResume(0xc0000005u,1,base+0x1d5cb8a,0,3,pinned));           // a write
      CHECK(!cullResume(0x80000003u,0,base+0x1d5cb8a,0,3,pinned));           // another exception
      CHECK(!cullResume(0xc0000005u,0,base+0x1d5cb8a,0,3,none)); }            // not installed
    // The Xbox app's build: its own places, and its own registers. The walk keeps the rep object in rbp and stores rbx at its end, so
    // leaving it must zero rbx and keep rbp; the culling job holds the drawable in rdi.
    { auto img=std::make_unique<mod::fakexbox::Image>();const auto& b=img->sampler.base;const uint64_t at=b.address(),last=at+0x8800000;const Places x=places(b);
      CHECK(x.image==at&&x.xbox&&x.call==at+0x23267d8&&x.walkEnd==at+0x23de282&&x.manager==b+0x578c130);
      CHECK(matches(0xc0000005u,8,0,0,at+0x23267d8,x.call,x.image,last)&&abandonsQueue(at+0x23de260,x)&&!abandonsQueue(b+0x237e2b0,x));
      CHECK(walkFault(0xc0000005u,0,0,at+0x23de278,0x1234,x,last)==0&&walkFault(0xc0000005u,0,0,at+0x23de217,0x1234,x,last)==0&&walkFault(0xc0000005u,0,0,at+0x23de282,0,x,last)<0&&walkFault(0xc0000005u,0,0,at+0x23de216,0,x,last)<0);
      CHECK(walkFault(0xc0000005u,8,0,0,at+0x23de260,x,last)==8&&walkFault(0xc0000005u,8,0,0,at+0x23de276,x,last)==8&&walkFault(0xc0000005u,8,0,0,at+0x23de27a,x,last)==8&&walkFault(0xc0000005u,8,0,0,at+0x23de273,x,last)<0);
      CHECK(nearWalk(at+0x2326790,x)&&nearWalk(at+0x23267de,x)&&!nearWalk(at+0x23267df,x)&&nearWalk(at+0x23de281,x));
      CHECK(holdsEntityLock(at+0x23da569,0x9000,x)&&holdsEntityLock(at+0x23da7f4,0x9000,x)&&!holdsEntityLock(at+0x23da7f5,0x9000,x)&&!holdsEntityLock(at+0x23da568,0x9000,x));
      CHECK(cullResume(0xc0000005u,0,at+0x1dea1bb,0,3,x)==at+0x1dea22c&&cullResume(0xc0000005u,0,at+0x1dea1c5,9,0,x)==at+0x1dea22c&&cullResume(0xc0000005u,0,at+0x1dea1cb,9,0,x)==at+0x1dea22c);
      CHECK(!cullResume(0xc0000005u,0,at+0x1dea1be,0,0,x)&&!cullResume(0xc0000005u,0,at+0x1dea1bb,9,0,x));
      struct Regs{uint64_t Rbx=1,Rbp=2,Rsi=3,Rdi=4,R14=5,Rip=6;};
      Regs r;CHECK(walkRep(r,x)==2&&cullObject(r,x)==4);leaveWalk(r,x);CHECK(r.Rbx==0&&r.Rbp==2&&r.Rip==x.walkEnd);
      Regs q;CHECK(walkRep(q,pinned)==3&&cullObject(q,pinned)==5);leaveWalk(q,pinned);CHECK(q.Rbp==0&&q.Rbx==1&&q.Rsi==3&&q.Rip==image+0x237e2d2);
      CHECK(x.slotAt==0x98&&x.objectAt==0xb8&&!x.lowAt&&pinned.slotAt==0x90&&pinned.objectAt==0xc0&&pinned.lowAt==0xc8);
      CHECK(guardedCode(true).tail!=guardedCode(false).tail&&guardedCode(true).reads.size()==14&&guardedCode(false).reads.size()==14); }
    // Mending the drawable's back-pointers: only when the caller's frame, the tree and the drawable all agree.
    { CullFacts f;f.object=0x5000;f.stackObject=0x5000;f.slot=0x1c;f.stackSlot=0xc;f.nodes=0x9000;f.nodeCount=10;f.leaf=0x9000+24*3;f.leafCount=0x20;
      f.itemPointer=0x5008;f.objectLeaf=0;f.objectIndex=0xffffffffu;f.objectFlags=0x5523300;
      CHECK(cullRepairable(f));
      auto bad=[&](auto change){CullFacts g=f;change(g);return !cullRepairable(g);};
      CHECK(bad([](CullFacts& g){g.stackObject=0x6000;}));CHECK(bad([](CullFacts& g){g.stackSlot=1;}));
      CHECK(bad([](CullFacts& g){g.leaf=0x9000+24*10;}));CHECK(bad([](CullFacts& g){g.leaf=0x9000+25;}));CHECK(bad([](CullFacts& g){g.leaf=0x8000;}));
      CHECK(bad([](CullFacts& g){g.leafCount=0x1c;}));CHECK(bad([](CullFacts& g){g.itemPointer=0x5000;}));
      CHECK(bad([](CullFacts& g){g.objectLeaf=0x9000;}));CHECK(bad([](CullFacts& g){g.objectIndex=3;}));
      CHECK(bad([](CullFacts& g){g.objectFlags&=~(1u<<26);}));CHECK(bad([](CullFacts& g){g.objectFlags&=~(1u<<9);}));CHECK(bad([](CullFacts& g){g.nodes=0;})); }
    if(!failures)std::puts("creation callback guard checks passed");
    return failures?1:0;
}
