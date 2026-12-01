#include "bt_identity.h"
#include "authority.h"
#include <algorithm>
#include <cstdio>
#include <random>
using namespace mod::bt_identity;
namespace {
int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"bt identity line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
UUID uuid(const char* s){UUID id{};for(unsigned i=0;i<16;++i){unsigned b=0;std::sscanf(s+2*i,"%2x",&b);id[i]=uint8_t(b);}return id;}
}
int main(){
    UUID a{};a[0]=1;UUID b=a;b[15]=2;
    CHECK(memberKey({})==0);CHECK(memberKey(a)!=memberKey(b));
    CHECK(memberKey(a)==0x200f14dea4c24ull);   // fixed FNV-1a low 40 bits, independent of host endian
    CHECK(validKey(memberKey(a)));CHECK(!(memberKey(a)&mod::authority::EpochMask));
    CHECK(!(memberKey(a)&(TrapBit|(uint64_t(1)<<50))));
    CHECK(!validKey(0));CHECK(!validKey(uint64_t(1)<<50));CHECK(!validKey(KeyBit|(uint64_t(1)<<48)));
    CHECK(!validKey(mod::authority::withEpoch(memberKey(a),1)));
    CHECK(validKey(TrapBit|123));CHECK(!validKey(TrapBit|KeyBit));
    Record r;r.locator=a;r.area=b;r.generation=3;r.actor=10;
    Record s=r;s.locator=b;s.kind=Kind::Hunter;s.actor=11;s.generation=4;
    Manifest m;CHECK(m.update(0xfffffffe,{r,s}));
    CHECK(m.presence(r.key())==Presence::Present);CHECK(m.find(s.key())->kind==Kind::Hunter);
    CHECK(m.find(s.key())->generation==4&&m.find(s.key())->area==b);
    CHECK(m.update(0xffffffff,{s,r}));CHECK(m.entries().size()==2);
    CHECK(m.update(0,{r}));CHECK(m.presence(s.key())==Presence::Absent);
    CHECK(!m.update(0xffffffff,{s,r}));CHECK(!m.update(0,{s,r}));CHECK(m.find(s.key())==nullptr);
    r.dead=true;CHECK(m.update(1,{r}));CHECK(m.presence(r.key())==Presence::Dead);
    CHECK(m.update(2,{}));CHECK(m.presence(r.key())==Presence::Absent);
    // A real 40-bit hash collision from different full UUIDs: BOTH actors are excluded, regardless of pool order.
    r.locator=uuid("17f00cd62dfe2091b64f71004358fb00");r.dead=false;
    s.locator=uuid("63231e54f5774aaa005f44d0c59c0fac");
    CHECK(r.locator!=s.locator&&r.key()==s.key());
    Manifest local,peer;CHECK(local.update(1,{r}));CHECK(peer.update(1,{s}));
    local.excludeConflicts(peer);peer.excludeConflicts(local);CHECK(!local.find(r.key())&&!peer.find(s.key()));
    CHECK(local.presence(r.key())==Presence::Collision&&peer.presence(s.key())==Presence::Collision);
    CHECK(local.update(2,{r}));CHECK(peer.update(2,{}));local.excludeConflicts(peer);CHECK(local.find(r.key()));   // peer absent
    auto copy=r;copy.actor=99;copy.dead=true;CHECK(compatible(r,copy));
    ++copy.generation;CHECK(!compatible(r,copy));CHECK(peer.update(3,{copy}));local.excludeConflicts(peer);CHECK(!local.find(r.key()));
    copy=r;copy.area[0]^=1;CHECK(!compatible(r,copy));copy=r;copy.kind=Kind::Whale;CHECK(!compatible(r,copy));
    CHECK(m.update(3,{r,s}));CHECK(m.presence(r.key())==Presence::Collision);CHECK(m.find(r.key())==nullptr);CHECK(m.entries().empty());
    CHECK(m.update(4,{s,r}));CHECK(m.find(s.key())==nullptr);
    s=r;s.actor=12;CHECK(m.update(5,{r,s}));CHECK(m.find(r.key())==nullptr);   // two actors with one UUID
    s.locator={};s.trapKey=TrapBit|57;CHECK(m.update(6,{s}));CHECK(m.find(s.key())->trapKey==s.trapKey);
    auto bad=s;bad.trapKey=memberKey(a);CHECK(!m.update(7,{bad}));
    bad=s;bad.locator=a;CHECK(!m.update(7,{bad}));
    bad=s;bad.kind=Kind(255);CHECK(!m.update(7,{bad}));
    bad=s;bad.actor=0;CHECK(!m.update(7,{bad}));CHECK(m.find(s.key())!=nullptr);
    // Reordered inventories, one missing item, explicit death and stream-out stay distinct over many revisions.
    std::vector<Record> inventory;for(unsigned i=1;i<80;++i){Record x;x.actor=i;x.locator[0]=uint8_t(i);inventory.push_back(x);}
    std::mt19937 rng(17);
    for(unsigned i=7;i<107;++i){std::shuffle(inventory.begin(),inventory.end(),rng);CHECK(m.update(i,inventory));
        CHECK(m.entries().size()==inventory.size());for(const auto& x:inventory)CHECK(m.find(x.key())->actor==x.actor);}
    std::printf("bt identity: %s\n",failures?"FAILED":"passed");return failures?1:0;
}
