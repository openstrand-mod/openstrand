#include "hot_reload.h"
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>
#define CHECK(x) do {if(!(x)){std::cerr<<"reload oracle: "<<__LINE__<<" "<<#x<<'\n';std::exit(1);}} while(0)
using namespace redirect::reload;
struct FakeLoader {
    bool allow=true,stageOk=true,stopOk=true,unloadOk=true,initOk=true;
    bool callbacks=true,old=true,candidate=false,stopped=false;
    unsigned hooks=3,threads=2,sockets=1,actors=4,stages=0,stops=0,unloads=0;
    std::string order;
    bool ready(){order+='r';return allow;}
    bool stage(){order+='s';++stages;candidate=true;return stageOk;}
    void discard(){order+='x';candidate=false;}
    void detach(){order+='d';callbacks=false;}
    bool shutdown(){CHECK(!callbacks);order+='q';++stops;if(!stopOk)return false;
        hooks=threads=sockets=actors=0;stopped=true;return true;}
    bool unload(){CHECK(stopped&&!callbacks&&hooks==0&&threads==0&&sockets==0&&actors==0);
        order+='u';++unloads;if(!unloadOk)return false;old=false;return true;}
    bool init(){CHECK(!old&&candidate&&!callbacks);order+='i';return initOk;}
    void attach(){CHECK(candidate&&!old);order+='a';old=true;candidate=false;stopped=false;
        hooks=3;threads=2;sockets=1;actors=4;callbacks=true;}
};
int main(){
    CHECK(!enabled(true,false,"",true));CHECK(!enabled(true,false,"0",true));
    CHECK(!enabled(true,false,"true",true));CHECK(!enabled(false,false,"1",true));
    CHECK(!enabled(true,true,"1",true));CHECK(!enabled(true,false,"1",false));CHECK(enabled(true,false,"1",true));
    CHECK(inputIdle(false,false,false));CHECK(!inputIdle(true,false,false));
    CHECK(!inputIdle(false,true,false));CHECK(!inputIdle(false,false,true));
    CHECK(requestSequence("reload 12-abc 2\n","12-abc")==2);
    CHECK(requestSequence("reload 12-abc 2\n","13-abc")==0);
    for(auto s:{"reload 12-abc 0\n","reload 12-abc -1\n","reload 12-abc 1","reload 12-abc 1\nextra","reload 12-abc 18446744073709551616\n"})CHECK(requestSequence(s,"12-abc")==0);
    {Machine m;FakeLoader f;CHECK(m.request(false,1,f)==Result::Disabled);CHECK(f.order.empty());
     CHECK(m.request(true,1,f)==Result::Reloaded);CHECK(f.order=="rsdquia");
     CHECK(m.request(true,1,f)==Result::Duplicate);CHECK(m.request(true,0,f)==Result::Duplicate);
     CHECK(m.request(true,2,f)==Result::Reloaded);CHECK(f.stops==2&&f.unloads==2&&f.callbacks);}
    {Machine m;FakeLoader f;f.allow=false;CHECK(m.request(true,1,f)==Result::Refused);CHECK(f.callbacks&&f.old&&f.stages==0);}
    {Machine m;FakeLoader f;f.stageOk=false;CHECK(m.request(true,1,f)==Result::StageFailed);
     CHECK(f.old&&f.callbacks&&!f.candidate&&f.stops==0);f.stageOk=true;CHECK(m.request(true,2,f)==Result::Reloaded);}
    {Machine m;FakeLoader f;f.stopOk=false;CHECK(m.request(true,1,f)==Result::StopFailed);CHECK(f.unloads==0&&f.old&&!f.callbacks);
     CHECK(m.request(true,2,f)==Result::Refused);CHECK(m.state()==State::Failed);}
    {Machine m;FakeLoader f;f.unloadOk=false;CHECK(m.request(true,1,f)==Result::UnloadFailed);CHECK(f.old&&!f.callbacks);}
    {Machine m;FakeLoader f;f.initOk=false;CHECK(m.request(true,1,f)==Result::InitFailed);CHECK(!f.old&&!f.callbacks);}
    // Stress the actual proxy lease against readers that pause across close/reopen.
    Calls calls;calls.open();
    {Lease l(calls);CHECK(l);calls.close();CHECK(!calls.drained());Lease refused(calls);CHECK(!refused);}
    CHECK(calls.drained());calls.open();
    std::atomic<bool> done{false};std::atomic<unsigned> inside{0};
    std::vector<std::thread> readers;
    for(unsigned i=0;i<3;++i)readers.emplace_back([&]{while(!done){Lease l(calls);if(l){++inside;std::this_thread::yield();--inside;}}});
    for(unsigned n=0;n<2000;++n){calls.close();while(!calls.drained())std::this_thread::yield();CHECK(inside==0);calls.open();}
    done=true;for(auto& t:readers)t.join();calls.close();CHECK(calls.drained());
    std::cout<<"reload state machine, fake-world shutdown and callback leases passed\n";
}
