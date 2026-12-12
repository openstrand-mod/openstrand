// codepatch.h on fake memory: the store forms, the jump encoder, groups applied all or none and put back, restoreAll()
// and the thunk arena. Each protection has a MUTANT_CODEPATCH_* macro this test must fail on (Makefile codepatch-test).
#include "codepatch.h"
#include "codepins.h"
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::codepatch;
namespace hotload=mod::hotload;
namespace {
// Game memory: a byte map, unreadable outside [Low, High); write number `failAt` (0-based) refused; pages handed out from
// a pool of fake addresses, executable ones recorded with the `near` they were asked for.
struct FakeMemory final : Memory {
    static constexpr uint64_t Low=0x140001000,High=0x140100000;
    std::map<uint64_t,uint8_t> bytes;unsigned writes=0;int failAt=-1;size_t left=0,flushes=0;bool leaveProtection=false;
    std::vector<std::pair<uint64_t,size_t>> asked;std::vector<std::vector<uint8_t>> pool;bool noPages=false;
    uint8_t at(uint64_t a) const {auto it=bytes.find(a);return it==bytes.end()?0xCC:it->second;}
    bool read(uint64_t a,void* out,size_t n) override {
        if(a<Low||a+n>High)return false;
        for(size_t i=0;i<n;++i)static_cast<uint8_t*>(out)[i]=at(a+i);
        return true;}
    bool write(uint64_t a,const void* in,size_t n) override {
        if(a<Low||a+n>High)return false;
        if(int(writes)==failAt){++writes;return false;}
        ++writes;for(size_t i=0;i<n;++i)bytes[a+i]=static_cast<const uint8_t*>(in)[i];
        if(leaveProtection)++left;
        return true;}
    uint8_t* pages(uint64_t near,size_t n,bool executable) override {
        if(noPages)return nullptr;
        if(executable)asked.emplace_back(near,n);
        pool.emplace_back(n+16,0);auto* p=pool.back().data();return p+((16-(reinterpret_cast<uintptr_t>(p)&15))&15);}
    void release(void*) override {}
    void flush(const void*,size_t) override {++flushes;}
    size_t protectionsLeft() const override {return left;}
    std::vector<uint8_t> get(uint64_t a,size_t n) const {std::vector<uint8_t> v(n);for(size_t i=0;i<n;++i)v[i]=at(a+i);return v;}
};
std::vector<uint8_t> v(std::initializer_list<uint8_t> x){return x;}
constexpr uint64_t A=0x140010000;
void stores(){
    // Both install and restore expose only a self-jump while the 14/16-byte tail changes.
    for(size_t n:{14,16})for(size_t off:{0,1,62,63}){
        alignas(64) uint8_t bytes[128];std::memset(bytes,0xcc,sizeof bytes);
        uint8_t patch[16];std::memset(patch,0x90,sizeof patch);patch[0]=0xff;patch[1]=0x25;
        for(bool restore:{false,true}){
            uint8_t original[16];std::memset(original,0xcc,sizeof original);
            const auto* src=restore?original:patch;bool copied=false;
            detail::copyExecutable(reinterpret_cast<uint64_t>(bytes+off),src,n,[&](void* out,const void* in,size_t len){
                copied=true;
                if(off!=63){CHECK(bytes[off]==0xeb&&bytes[off+1]==0xfe);CHECK(out==bytes+off+2&&len==n-2);}
                else CHECK(out==bytes+off&&len==n);
                std::memcpy(out,in,len);
            });
            CHECK(copied&&std::memcmp(bytes+off,src,n)==0);
        }
        store(reinterpret_cast<uint64_t>(bytes+off),patch,n,false);CHECK(std::memcmp(bytes+off,patch,n)==0);
    }
    CHECK(storeFor(A,8)==Store::Atomic8);
    CHECK(storeFor(A+2,6)==Store::Atomic8);        // 6 bytes inside one aligned word (godmode's branch)
    CHECK(storeFor(A+4,4)==Store::Atomic8);
    CHECK(storeFor(A+5,4)==Store::Single);         // a rel32 across a word, inside a cache line: one store as before
    CHECK(storeFor(A+62,4)==Store::Copy);          // across a cache line
    CHECK(storeFor(A+1,12)==Store::Copy);
    CHECK(storeFor(A,0)==Store::Copy);
    // The atomic form keeps the word's other bytes.
    alignas(8) uint8_t word[16];for(int i=0;i<16;++i)word[i]=uint8_t(i);
    const uint8_t six[6]={0xa0,0xa1,0xa2,0xa3,0xa4,0xa5};
    store(reinterpret_cast<uint64_t>(word)+1,six,6);
    CHECK(word[0]==0&&word[1]==0xa0&&word[6]==0xa5&&word[7]==7&&word[8]==8);
    const uint8_t four[4]={1,2,3,4};store(reinterpret_cast<uint64_t>(word)+6,four,4);
    CHECK(word[5]==0xa4&&word[6]==1&&word[9]==4&&word[10]==10);
}
void encoder(){
    const uint64_t to=0x1122334455667788;
    CHECK(jump(Jump::Rax12,A,to)==v({0x48,0xb8,0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,0xff,0xe0}));
    CHECK(jump(Jump::R11_13,A,to)==v({0x49,0xbb,0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,0x41,0xff,0xe3}));
    CHECK(jump(Jump::Ind14,A,to)==v({0xff,0x25,0,0,0,0,0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11}));
    CHECK(jump(Jump::Rel5,A,A+0x105)==v({0xe9,0x00,0x01,0,0}));
    CHECK(jump(Jump::Call5,A+0x100,A)==v({0xe8,0xfb,0xfe,0xff,0xff}));
    CHECK(jump(Jump::Call5,A,A+0x10,9)==v({0xe8,0x0b,0,0,0,0x90,0x90,0x90,0x90}));   // a call over a 9-byte store, nops after
    CHECK(jump(Jump::Rax12,A,to,8).empty());                                         // does not fit
    CHECK(jump(Jump::Rel5,A,A+0x90000000ull).empty());                               // out of reach
    CHECK(jump(Jump::Rel5,A+0x90000000ull,A).empty());
    CHECK(rel32(A+5,A)==-5);
    CHECK(!rel32(A,A+0x80000000ull+5));
    CHECK(rel32(A,A+0x7fffffff)==0x7fffffff);
    for(auto j:{Jump::Rax12,Jump::R11_13,Jump::Ind14,Jump::Rel5,Jump::Call5})CHECK(jump(j,A,A+64).size()==size(j));
}
// A group of four patches, each write in turn refused: nothing of the group stays, in memory or the table.
void allOrNone(){
    for(int k=0;k<4;++k){
        FakeMemory m;hotload::PatchTable t;Group g("clamp",m,t);
        const auto before=m.get(A,0x200);m.failAt=k;std::string why;
        const bool ok=g.apply({code("pad",A,jump(Jump::R11_13,A,0x7ff000001000)),code("site",A+0x100,jump(Jump::Call5,A+0x100,A,9)),
                               code("pad2",A+0x40,jump(Jump::R11_13,A+0x40,0x7ff000001100)),slot("slot",A+0x180,0x7ff000002000)},why);
        CHECK(!ok);CHECK(m.get(A,0x200)==before);CHECK(t.all().empty());CHECK(!g.live());
        CHECK(why.find("clamp ")==0);
    }
    FakeMemory m;hotload::PatchTable t;Group g("clamp",m,t);std::string why;
    CHECK(g.apply({code("pad",A,jump(Jump::R11_13,A,0x7ff000001000)),code("site",A+0x100,jump(Jump::Call5,A+0x100,A,9))},why));
    CHECK(g.live()&&g.size()==2&&t.all().size()==2&&m.get(A+0x100,1)==v({0xe8}));
}
void expectAndAlign(){
    FakeMemory m;hotload::PatchTable t;Group g("swap",m,t);std::string why;
    m.bytes[A]=0x11;
    // The bytes there are not the expected ones: refused, the earlier patch of the call put back.
    CHECK(!g.apply({code("first",A+0x20,v({1,2,3})),code("pin",A,v({0x22}),v({0x33}))},why));
    CHECK(why.find("not the expected")!=std::string::npos);CHECK(m.at(A+0x20)==0xCC&&t.all().empty());
    // A slot must be one aligned word.
    why.clear();CHECK(!g.apply({slot("vt",A+4,0x1234)},why));CHECK(why.find("aligned")!=std::string::npos);CHECK(t.all().empty());
    why.clear();CHECK(g.apply({slot("vt",A+8,0x1234,0xCCCCCCCCCCCCCCCCull)},why));
    CHECK(m.get(A+8,8)==bytesOf(uint64_t(0x1234)));
    // Expected bytes of another size are a caller's mistake, refused.
    Item bad=code("odd",A+0x60,v({1,2}),v({0xcc}));why.clear();CHECK(!g.apply({bad},why));
    // A page's protection left unrestored is noted, not a failure.
    m.leaveProtection=true;why.clear();CHECK(g.apply({code("late",A+0x80,v({9}))},why));CHECK(why.find("protection")!=std::string::npos);
}
void restoring(){
    FakeMemory m;hotload::PatchTable t;Group a("a",m,t),b("b",m,t);std::string why;
    CHECK(a.apply({code("one",A,v({1,1})),code("two",A+0x10,v({2,2}))},why));
    CHECK(b.apply({code("three",A+0x20,v({3}))},why));
    // Two groups on the same bytes: refused (the table's own rule).
    CHECK(!b.apply({code("over",A+1,v({4}))},why));
    // Restore puts a group's bytes back and only its own.
    CHECK(a.restore(why));CHECK(m.at(A)==0xCC&&m.at(A+0x10)==0xCC&&m.at(A+0x20)==3);CHECK(!a.live()&&b.live());
    // Someone else's bytes since: left in place, reported, still in the table.
    CHECK(a.apply({code("one",A,v({1,1}))},why));m.bytes[A]=0x77;why.clear();
    CHECK(!a.restore(why));CHECK(m.at(A)==0x77&&a.live());CHECK(!why.empty());
    // The original bytes back already (someone put them back): forgotten, counts as back.
    m.bytes[A]=0xCC;m.bytes[A+1]=0xCC;CHECK(a.restore(why));CHECK(!a.live());
    // Reapplied after a restore: the group takes its patches again.
    CHECK(a.apply({code("one",A,v({1,1}))},why));CHECK(a.live());
    // restoreAll(): every patch back, newest first; the groups see it.
    const auto r=restoreAll(m,t);CHECK(r.restored==2&&r.conflicts.empty());
    CHECK(m.at(A)==0xCC&&m.at(A+0x20)==0xCC&&t.all().empty());CHECK(!a.live()&&!b.live());
    CHECK(a.restore(why));   // nothing left to do
    // Newest first: two patches side by side, the later written over the earlier's neighbour bytes, both go back.
    CHECK(a.apply({code("x",A,v({5})),code("y",A+1,v({6}))},why));CHECK(restoreAll(m,t).restored==2&&m.get(A,2)==v({0xCC,0xCC}));
}
void arenaPieces(){
    FakeMemory m;Arena ar(m,0x140200000);
    uint8_t* p=ar.take(20);uint8_t* q=ar.take(1);
    CHECK(p&&q&&(reinterpret_cast<uintptr_t>(p)&15)==0&&q==p+32);
    CHECK(m.asked.size()==1&&m.asked[0].first==0x140200000&&m.asked[0].second==Arena::Chunk);   // near the image, one chunk
    const uint8_t code[3]={0xc3,0x90,0xcc};uint8_t* r=ar.put(code,3);CHECK(r&&std::memcmp(r,code,3)==0&&m.flushes==1&&r==q+16);
    uint8_t* big=ar.take(Arena::Chunk+1);CHECK(big&&m.asked.size()==2&&ar.chunks()==2);    // a large piece: pages of its own
    uint8_t* after=ar.take(16);CHECK(after==r+16);                                          // the chunk goes on after it
    for(int i=0;i<5000;++i){ar.take(16);}CHECK(ar.chunks()==3);                            // a full chunk: a new one
    FakeMemory none;none.noPages=true;Arena empty(none,1);CHECK(!empty.take(16)&&!empty.put(code,3));
    CHECK(!ar.take(0));
}
}
// A build check that runs after the mod's own hook still sees the game's code; a patch by anything else is still refused.
void ownPatches(){
    namespace discovery=mod::discovery;namespace codepins=mod::codepins;
    alignas(16) static uint8_t game[64];for(size_t i=0;i<sizeof game;++i)game[i]=uint8_t(i+1);
    const uint64_t at=reinterpret_cast<uint64_t>(game);
    discovery::Sampler s([](uint64_t a,void* out,size_t n){std::memcpy(out,reinterpret_cast<const void*>(a),n);return true;},at);
    s.sections={{at,sizeof game,true}};
    const codepins::Table pins={{"start",8,{9,10,11,12,13,14,15,16}}};
    CHECK(codepins::check(s,pins).empty());
    Group gate("gate");std::string why;CHECK(gate.apply({code("start",at+10,{0x90,0x90,0x90},{11,12,13})},why));
    CHECK(game[10]==0x90&&codepins::check(s,pins).empty());
    uint8_t got[4]{};CHECK(codepins::read(s,at+12,got,4)&&got[0]==13&&got[1]==14);          // a read that starts inside the patch
    Group again("again");CHECK(!again.apply({code("start",at+10,{1,1,1},{11,12,13})},why));   // and no second patch on it
    game[11]=0xcc;CHECK(!codepins::check(s,pins).empty());game[11]=0x90;                     // someone else wrote over ours
    game[14]=0xcc;CHECK(!codepins::check(s,pins).empty());game[14]=15;                       // or beside it
    CHECK(gate.restore()&&codepins::check(s,pins).empty());
}
int main(){
    stores();encoder();allOrNone();expectAndAlign();restoring();arenaPieces();ownPatches();
    if(failures){std::fprintf(stderr,"codepatch test: %d failures\n",failures);return 1;}
    std::puts("codepatch test: stores, jump encoder, groups all-or-none, restore, restoreAll, arena passed");
    return 0;
}
