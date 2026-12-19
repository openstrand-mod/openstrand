#include "structure_social.h"
#include "discovery.h"
#include <vector>
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::structure_social;
struct Memory : testsup::RegionMemory {
    static constexpr uint64_t Object=0x10000,String=0x20000,Base=0x140000000;
    unsigned resolved=0,bound=0,updated=0,released=0;uint32_t user=7,total=0;bool bindOk=true;
    std::string creator,name;
    mod::own_strand::Structure st;
    Memory(){blocks[Object].resize(0x600);blocks[String].resize(64);
        st.record.object=Object;st.record.id=100123;st.online="lABCDEF123456";st.owner=2;
        put(Object+0x30,st.record.id);put<uint8_t>(Object+0x36,2);put<uint8_t>(Object+0xb2,2);put(Object+0xb8,String+16);
        put<uint32_t>(String+8,st.online.size());std::memcpy(at(String+16,st.online.size()),st.online.data(),st.online.size());}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t a,void* p,size_t n){return read(a,p,n);},Base);}
    Calls calls(){Calls c;
        c.user=[this](const std::string& id,const std::string& label){++resolved;creator=id;name=label;return user;};
        c.release=[this](uint32_t id){CHECK(id==user);++released;};
        c.bind=[this](uint64_t o,uint32_t id){CHECK(o==Object&&id==user);++bound;if(!bindOk)return false;put(Object+0xb4,id);put<uint32_t>(Object+0x3c,91);return true;};
        c.likes=[this](uint64_t o,uint32_t n){CHECK(o==Object&&get<uint32_t>(o+0x3c)==91);++updated;total=n;return true;};return c;}
};
static void labels(){
    Memory m;auto s=m.sampler();auto c=m.calls();Metadata social{"zygo_builder","Ren\xc3\xa9 \xc2\xb7 North",14};
    CHECK(apply(s,m.st,social,c));CHECK(m.creator==social.creator&&m.name==social.name&&m.total==14);
    CHECK(m.bound==1&&m.resolved==1&&m.released==1&&m.get<uint32_t>(Memory::Object+0xb4)==7);
    // A repeated answer never destroys the like record (its pending locally given likes belong to the game).
    social.likes=19;CHECK(apply(s,m.st,social,c));CHECK(m.bound==1&&m.updated==2&&m.total==19&&m.released==2);
    // A recreated record / load with a zero key is registered again, even if the user id is the same.
    m.put<uint32_t>(Memory::Object+0x3c,0);CHECK(apply(s,m.st,social,c)&&m.bound==2);
    // Failure to register must not send a total to some earlier like key.
    m.put<uint32_t>(Memory::Object+0xb4,0);m.bindOk=false;
    CHECK(!apply(s,m.st,social,c)&&m.updated==3&&m.released==4);
    m.user=1;CHECK(!apply(s,m.st,social,c)&&m.updated==3&&m.released==5);
    m.user=0;CHECK(!apply(s,m.st,social,c)&&m.updated==3&&m.released==5);
}
static void protection(){
    const Metadata social{"zygo_builder","Builder",12};
    // A changed table entry, an own/game record, an unreadable id or a pending construction never receives a name.
    for(unsigned mode=0;mode<9;++mode){Memory m;auto s=m.sampler();auto st=m.st;
        if(mode==0)m.put<uint8_t>(Memory::Object+0xb2,1);
        if(mode==1)m.put<uint8_t>(Memory::Object+0xb2,0);
        if(mode==2)m.put<uint32_t>(Memory::Object+0x30,999);
        if(mode==3)m.put<uint8_t>(Memory::Object+0x36,0);
        if(mode==4)st.online[1]='Z';
        if(mode==5)m.put<uint64_t>(Memory::Object+0xb8,0);
        if(mode==6)m.blocks.erase(Memory::String);
        if(mode==7)st.record.object=0;
        if(mode==8)m.put<uint32_t>(Memory::String+8,65);
        CHECK(!apply(s,st,social,m.calls())&&m.resolved==0&&m.bound==0&&m.updated==0);}
    for(auto bad:std::vector<Metadata>{{"","Builder",1},{"zygo_builder","Builder",-1},{std::string(65,'a'),"Builder",1},{"zygo_builder",std::string(129,'a'),1},{"zygo_builder",std::string("A\0B",3),1}}){
        Memory m;auto s=m.sampler();CHECK(!apply(s,m.st,bad,m.calls())&&m.resolved==0);}
}
static void pacing(){
    const std::array<uint8_t,10> original={0x69,0x88,0xd8,0,0,0,0xe8,3,0,0};
    Memory m;m.blocks[Memory::Base+HistoryPace]={original.begin(),original.end()};
    unsigned writes=0;auto read=[&](uint64_t a,uint8_t* p,size_t n){return m.read(a,p,n);};
    auto write=[&](uint64_t a,const uint8_t* p,size_t n){++writes;auto* q=m.at(a,n);if(!q)return false;std::memcpy(q,p,n);return true;};
    CHECK(patchHistory(Memory::Base,read,write)&&writes==1);
    // Interpret the resulting instruction: ECX must be the interval in ms, independent of settings, followed by NOPs.
    auto& code=m.blocks.at(Memory::Base+HistoryPace);uint32_t interval=0;std::memcpy(&interval,code.data()+1,4);
    CHECK(code[0]==0xb9&&interval==3000);
    for(size_t n=5;n<code.size();++n)CHECK(code[n]==0x90);
    for(size_t n=0;n<original.size();++n){m.blocks[Memory::Base+HistoryPace]={original.begin(),original.end()};m.blocks[Memory::Base+HistoryPace][n]^=1;writes=0;
        CHECK(!patchHistory(Memory::Base,read,write)&&writes==0);}
    m.blocks.clear();CHECK(!patchHistory(Memory::Base,read,write)&&writes==0);
    m.blocks[Memory::Base+HistoryPace]={original.begin(),original.end()};
    CHECK(!patchHistory(Memory::Base,read,[](uint64_t,const uint8_t*,size_t){return false;}));
    // A write that changes three bytes and then fails leaves the game's instruction as it was.
    bool once=false;
    CHECK(!patchHistory(Memory::Base,read,[&](uint64_t a,const uint8_t* p,size_t n){
        if(once){std::memcpy(m.at(a,n),p,n);return true;}once=true;std::memcpy(m.at(a,3),p,3);return false;}));
    CHECK(m.blocks.at(Memory::Base+HistoryPace)==std::vector<uint8_t>(original.begin(),original.end()));
}
static void memo(){
    Memory m;auto s=m.sampler();auto c=m.calls();Memo done;Metadata social{"zygo_builder","Builder",4};
    CHECK(apply(s,m.st,social,c,&done)&&m.resolved==1&&m.bound==1&&m.updated==1&&done.size()==1);
    // A steady world: asked every step, nothing native is called again.
    for(int n=0;n<5;++n)CHECK(apply(s,m.st,social,c,&done));
    CHECK(m.resolved==1&&m.bound==1&&m.updated==1);
    // The server's like count changed: the total is given again (the record stays bound).
    social.likes=9;CHECK(apply(s,m.st,social,c,&done)&&m.updated==2&&m.total==9&&m.bound==1);
    CHECK(apply(s,m.st,social,c,&done)&&m.updated==2);
    // A new name from the server is published again.
    social.name="Builder 2";CHECK(apply(s,m.st,social,c,&done)&&m.resolved==3&&m.name=="Builder 2");
    // The game rebuilt its like record (key 0, as after a load): registered again, not skipped.
    m.put<uint32_t>(Memory::Object+0x3c,0);CHECK(apply(s,m.st,social,c,&done)&&m.bound==2&&m.updated==4);
    // The game's creator user changed under it: fixed again.
    m.put<uint32_t>(Memory::Object+0xb4,3);CHECK(apply(s,m.st,social,c,&done)&&m.bound==3&&m.get<uint32_t>(Memory::Object+0xb4)==7);
    // A failed native call is never remembered as done.
    Memo fresh;m.bindOk=false;m.put<uint32_t>(Memory::Object+0x3c,0);const unsigned before=m.bound;
    CHECK(!apply(s,m.st,social,c,&fresh)&&fresh.empty());m.bindOk=true;CHECK(apply(s,m.st,social,c,&fresh)&&m.bound==before+2&&fresh.size()==1);
    // A changed identity is still refused with a memo entry present.
    m.put<uint8_t>(Memory::Object+0xb2,1);const unsigned calls=m.resolved;CHECK(!apply(s,m.st,social,c,&done)&&m.resolved==calls);
}
// The Xbox app's build: the history pace at the map's place (the same instruction), each function's own first bytes there
// and the user record's state byte at +0x36.
static void xbox(){
    constexpr uint64_t B=0x140000000;
    struct P{uint32_t pinned,build;};
    static const P places[]={{0x190aa00,0x1959c00},{0x190ad20,0x19319a0},{0x190adf0,0x1959ee0},{0x2c48730,0x2dcce70},{0x2e157a0,0x2f7c690},
        {HistoryPace,0x2f8414f},{0x34abff0,0x3aaf760},{0x34ac430,0x3aaf780},{0x34ad380,0x3aaad90},{0x34b0100,0x3aaaa40}};
    static std::vector<mod::image::Run> runs;for(auto& p:places)runs.push_back({p.pinned,p.build,0x10});
    static const mod::image::Map xmap{"xbox","00",runs.data(),runs.size()};
    const mod::image::Base xb(B,&xmap);
    std::map<uint64_t,uint8_t> mem;
    auto put=[&](const mod::codepins::Pin& p,bool own){
        const std::vector<int16_t>* bytes=&p.bytes;
        if(own)for(auto& b:p.builds)if(std::string(b.build)=="xbox")bytes=&b.bytes;
        for(size_t i=0;i<bytes->size();++i)mem[xb+p.rva+i]=uint8_t((*bytes)[i]<0?0x5a:(*bytes)[i]);};
    auto reader=[&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;};
    mod::discovery::Sampler s{reader,xb};s.sections.push_back({B+0x1000,0x4000000,true});
    for(auto& p:pins())put(p,true);
    CHECK(mod::codepins::check(s,pins()).empty());
    unsigned refused=0;for(auto& p:pins()){if(p.builds.empty())continue;mem.clear();put(p,false);refused+=!mod::codepins::check(s,{p}).empty();}
    CHECK(refused==3);                                   // the pinned release, binding and total where the Xbox build's are
    CHECK(userStateAt(s)==0x36);
    {mod::discovery::Sampler ps{reader,mod::image::Base(B,nullptr)};CHECK(userStateAt(ps)==0x2e);}
    // The pace: the same 10 bytes at the place the map gives.
    const uint8_t original[10]={0x69,0x88,0xd8,0,0,0,0xe8,3,0,0};
    mem.clear();for(int i=0;i<10;++i)mem[B+0x2f8414f+i]=original[i];
    unsigned writes=0;
    auto read=[&](uint64_t a,uint8_t* p,size_t n){return reader(a,p,n);};
    auto write=[&](uint64_t a,const uint8_t* p,size_t n){++writes;for(size_t i=0;i<n;++i)mem[a+i]=p[i];return true;};
    CHECK(patchHistory(xb,read,write)&&writes==1&&mem[B+0x2f8414f]==0xb9&&mem[B+0x2f8414f+1]==0xb8&&mem[B+0x2f8414f+2]==0x0b);
}
int main(){xbox();labels();protection();pacing();memo();if(failures)return 1;std::puts("structure social oracles passed");}
