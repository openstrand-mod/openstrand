#include "structure_social.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
using namespace mod::structure_social;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"structure social oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct Memory {
    static constexpr uint64_t Object=0x10000,String=0x20000,Base=0x140000000;
    std::map<uint64_t,std::vector<uint8_t>> blocks;
    uint8_t* at(uint64_t a,size_t n){for(auto& b:blocks)if(a>=b.first&&a-b.first<=b.second.size()&&n<=b.second.size()-(a-b.first))return b.second.data()+a-b.first;return nullptr;}
    template<class T> void put(uint64_t a,T v){std::memcpy(at(a,sizeof v),&v,sizeof v);}
    template<class T> T get(uint64_t a){T v{};std::memcpy(&v,at(a,sizeof v),sizeof v);return v;}
    bool read(uint64_t a,void* p,size_t n){auto* q=at(a,n);if(!q)return false;std::memcpy(p,q,n);return true;}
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
int main(){labels();protection();pacing();memo();if(failures)return 1;std::puts("structure social oracles passed");}
