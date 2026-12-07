#include "fake_memory.h"
#include <array>
#include <vector>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include "../common/test_support.h"
using namespace mod::discovery;
using namespace fakemem;
template<class F> void rejected(F f,const char* oracle){bool caught=false;try{f();}catch(const std::exception&){caught=true;}require_msg(caught,oracle);}
int main(int argc,char** argv){
    try {
        std::string which=argc>1?argv[1]:"all";
        auto run=[&](const char* name,auto f){if(which=="all"||which==name)f();};
        run("clean",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);require_msg(m.signatures.size()==6,"six signatures");Options o;o.roots["player"]=0x3800;auto s=m.sample(100,o);require_msg(s.find("\"position_c8\":null")==std::string::npos,"position present");require_msg(s.find("\"coherent\":true")!=std::string::npos,"coherent");});
        run("hash",[]{Fake f;auto m=f.sampler();rejected([&]{m.scan("wrong",PinnedHash);},"hash oracle");require_msg(f.calls==0,"hash-before-read oracle");rejected([&]{m.scan(PinnedHash,"wrong");},"expected hash oracle");});
        run("unmapped",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);f.blocked=f.base+0x60c8;Options o;o.roots["player"]=0x3800;require_msg(m.sample(1,o).find("\"position_c8\":null")!=std::string::npos,"unmapped oracle");});
        run("torn",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);f.torn=true;unsigned char b[16];std::memset(b,42,16);
            require_msg(!m.read(f.base+0x4000,b,16)&&b[0]==42,"torn oracle");
            // One aligned value of up to 8 bytes cannot tear: it is read once, and a change between samples is just data.
            uint64_t v=7;require_msg(m.read(f.base+0x4000,&v,8),"aligned single read");unsigned char one=0;require_msg(m.read(f.base+0x4001,&one,1),"byte single read");
            uint32_t odd=0;require_msg(!m.read(f.base+0x4001,&odd,4),"unaligned value still double-read");
            // A block over the stack copies' 512 bytes takes the heap path: the same refusal.
            std::vector<unsigned char> big(600,42);require_msg(!m.read(f.base+0x4000,big.data(),big.size())&&big[0]==42,"torn oracle (large)");});
        run("short",[]{Fake f;auto m=f.sampler();f.deny=true;unsigned char b=42;require_msg(!m.read(f.base,&b,1)&&b==42,"short read oracle");
            unsigned char w[16];std::memset(w,42,16);require_msg(!m.read(f.base,w,16)&&w[0]==42,"short read oracle");
            std::vector<unsigned char> big(600,42);require_msg(!m.read(f.base,big.data(),big.size())&&big[0]==42,"short read oracle (large)");});
        run("null",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);f.put<uint64_t>(0x3800,0);Options o;o.roots["player"]=0x3800;require_msg(m.sample(1,o).find("\"position_c8\":null")!=std::string::npos,"null chain oracle");rejected([&]{m.pointer(f.base+0x3800);},"null pointer oracle");});
        run("duplicate",[]{Fake f;memcpy(f.data.data()+0x1800,f.data.data()+0x1100,32);f.put<int32_t>(0x1807,0x3000-0x180b);f.put<int32_t>(0x181a,0x3000-0x181e);auto m=f.sampler();rejected([&]{m.scan(PinnedHash,PinnedHash);},"duplicate oracle");});
        run("zero",[]{Fake f;f.data[0x1300]=0;auto m=f.sampler();rejected([&]{m.scan(PinnedHash,PinnedHash);},"zero oracle");});
        run("rip",[]{Fake f;f.put<int32_t>(0x131a,0x1800-0x131e);auto m=f.sampler();rejected([&]{m.scan(PinnedHash,PinnedHash);},"RIP target oracle");});
        run("rip_unmapped",[]{Fake f;f.blocked=f.base+0x3000;auto m=f.sampler();rejected([&]{m.scan(PinnedHash,PinnedHash);},"RIP readability oracle");});
        run("root_section",[]{Fake f;f.put<uint64_t>(0x1800,f.base+0x5000);auto m=f.sampler();m.scan(PinnedHash,PinnedHash);Options o;o.roots["player"]=0x1800;require_msg(m.sample(1,o).find("\"position_c8\":null")!=std::string::npos,"root section oracle");});
        run("section",[]{Fake f;f.put<uint32_t>(0x98+56,0x8000);auto m=f.sampler();rejected([&]{m.scan(PinnedHash,PinnedHash);},"section bounds oracle");});
        run("overflow",[]{Fake f;auto m=f.sampler();unsigned char b;require_msg(!m.read(UINT64_MAX,&b,2)&&f.calls==0,"overflow oracle");});
        run("save_count",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);f.put<int32_t>(0x4200+0x328,65);f.put<uint64_t>(0x4200+0x330,f.base+0x8000);for(unsigned i=0;i<65;++i)f.put<uint64_t>(0x8000+i*8,f.base+0x9000);require_msg(m.sample(1,{}).find("\"save_array_invalid\":null")!=std::string::npos,"save count oracle");});
        run("chain",[]{Fake f;bool changed=false;auto m=Sampler([&](uint64_t a,void* p,size_t n){bool ok=f.read(a,p,n);if(a==f.base+0x60c8){f.put<uint64_t>(0x5070,f.base+0x7000);changed=true;}return ok;},f.base);m.scan(PinnedHash,PinnedHash);Options o;o.roots["player"]=0x3800;require_msg(m.sample(1,o).find("\"coherent\":false")!=std::string::npos&&changed,"chain recheck oracle");});
        // The player is the local porter as localplayer.h finds it: player number 0 of the manager's list, whatever the
        // exported GetLocalPlayer's selection record (signature 1's target 0x3100, the record starts 4 bytes earlier) says.
        auto selection=[](Fake& f,int32_t index,int32_t mode,int32_t kind,uint64_t other){f.put<int32_t>(0x30fc,index);f.put<int32_t>(0x3100,mode);f.put<int32_t>(0x3104,kind);f.put<uint64_t>(0x310c,other);};
        run("selection",[&]{
            for(auto odd:{std::array<int64_t,4>{2,1,2,0},{2,0,2,0},{2,1,3,0},{2,1,2,1},{-1,1,2,0},{64,1,2,0},{0,1,2,0}}){Fake g;selection(g,int32_t(odd[0]),int32_t(odd[1]),int32_t(odd[2]),uint64_t(odd[3]));
                auto n=g.sampler();n.scan(PinnedHash,PinnedHash);auto s=n.sample(1,{});
                require_msg(s.find("\"position_c8\":null")==std::string::npos,"selection oracle: player number 0 is the porter whatever the selection record says");
                require_msg(s.find("\"coherent\":true")!=std::string::npos,"selection oracle: coherent");}
            Fake h;h.put<uint32_t>(Fake::Player+0x88,1);auto q=h.sampler();q.scan(PinnedHash,PinnedHash);
            require_msg(q.sample(1,{}).find("\"position_c8\":null")!=std::string::npos,"selection oracle: no player number 0, no player");});
        run("cargo",[]{Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);
            // The carrier component is at entity+0x54d0, never at Player+0x54d0 (the Player record is 0x6a0 bytes long).
            f.put<uint64_t>(0x6000+0x54d0,f.base+0x8000);f.put<uint64_t>(0x8000+0x50,f.base+0x8800);f.put<uint32_t>(0x8800+0xc8,0xcafe);
            f.put<uint64_t>(0x5000+0x54d0,f.base+0x9000);f.put<uint64_t>(0x9000+0x50,f.base+0x9800);f.put<uint32_t>(0x9800+0xc8,0xbad);
            Options o;o.roots["player"]=0x3800;auto s=m.sample(1,o);
            require_msg(s.find("\"address\":\"0x1088c8\"")!=std::string::npos,"cargo oracle: the id is read through the entity's carrier");
            require_msg(s.find("\"address\":\"0x1098c8\"")==std::string::npos,"cargo oracle: nothing is read through the Player record");});
        run("log_cap",[]{Budget b{100};require_msg(b.append(90)&&!b.append(11)&&b.bytes==90,"log cap oracle");});
        run("rate_cap",[]{Budget b{100};require_msg(b.sample(0)&&!b.sample(1)&&b.sample(50000)&&!b.sample(49999),"rate cap oracle");});
        run("kill",[]{auto dir=std::filesystem::temp_directory_path()/"discovery-test-stop";std::filesystem::create_directory(dir);require_msg(stopRequested(dir),"kill switch oracle");std::filesystem::remove(dir);require_msg(!stopRequested(dir),"absent kill switch oracle");});
        if(which=="dump"){Fake f;auto m=f.sampler();m.scan(PinnedHash,PinnedHash);Options o;o.roots["player"]=0x3800;std::cout<<m.sample(1,o)<<'\n';}
        else std::cout<<"discovery fake-memory checks passed: "<<which<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
