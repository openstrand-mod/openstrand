// Blood for a downed or caught player in group play (rescue.h), without a game: whom the key helps, the helper's asks
// and the answers that cost him, the helped player's gate (his own state, never stacking, each once), the two gauges
// after a transfusion, the answer's serial and the lines.
#include "rescue.h"
#include "fake_memory.h"
#include <cmath>
#include <cstdio>
using namespace mod::rescue;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"rescue oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
int main(){
    {   // The key's target: the nearest shown player within 3 m who is down or caught; nobody else.
        const uint16_t down=ds::Down,caught=ds::Caught;
        std::vector<Candidate> c{{1,{2,0,0},true,0},{2,{0,0,2.5},true,caught},{3,{1,0,0},false,down},{4,{0,2,0},true,down},{5,{0,0,8},true,down}};
        CHECK(target({0,0,0},c)==std::optional<uint64_t>(4));            // 2 m, down (1 is nearer but up; 3 not shown)
        CHECK(target({0,0,1},c)==std::optional<uint64_t>(2));            // 1.5 m, caught
        CHECK(!target({0,0,5},{{5,{0,0,8.5},true,down}}).has_value());   // 3.5 m: too far
        CHECK(!target({0,0,0},{{1,{1,0,0},true,ds::Sprint|ds::Crouch}}).has_value());   // near, but up
        CHECK(!target({0,0,0},{{1,{std::nan(""),0,0},true,down}}).has_value()&&!target({0,0,0},{}).has_value());
        CHECK(needsHelp(down)&&needsHelp(caught)&&needsHelp(down|caught)&&!needsHelp(ds::Rest|ds::Call));}
    {   // Gauges: a share of a real maximum only.
        CHECK(rate(1000,4000)==std::optional<double>(0.25)&&rate(4000,4000)==std::optional<double>(1.0));
        CHECK(!rate(1,0)&&!rate(-1,10)&&!rate(11,10)&&!rate(std::nan(""),10)&&!rate(1,2e6f));}
    {   // The answer's serial: percent and the ask's low 24 bits, both ways; percent 0 or above 100 is no answer.
        CHECK(answerSerial(25,0x01abcdef)==0x19abcdefu);
        auto a=parseAnswer(answerSerial(25,0x01abcdef));CHECK(a&&a->percent==25&&a->ask==0xabcdef);
        CHECK(!parseAnswer(0x00abcdef)&&!parseAnswer(0x65000001)&&parseAnswer(answerSerial(100,1))->percent==100);}
    {   // The helper: nobody near, too little blood or too soon refused; each answer matched once to an ask of the last
        // 15 s to that player; an answer nobody asked for costs nothing.
        Asker k;const uint64_t t=1000000;
        CHECK(!k.press(t,std::nullopt,1.0,7).ask&&k.press(t,std::nullopt,1.0,7).refused.find("nobody")==0);
        CHECK(!k.press(t,9,0.49,7).ask&&!k.press(t,9,std::nullopt,7).ask);   // less than half his blood; unknown
        auto p=k.press(t,9,0.5,7);CHECK(p.ask&&p.ask->target==9&&p.ask->serial==7&&p.refused.empty());
        CHECK(!k.press(t+2999,9,1.0,8).ask&&k.press(t+3000,12,1.0,8).ask);   // one every 3 s
        CHECK(k.pending(t+3000)==2);
        CHECK(!k.answered(12,answerSerial(25,7),t+3100));                    // the ask to 9 answered by 12: no
        CHECK(!k.answered(9,answerSerial(25,8),t+3100));                     // 9 answering the ask made to 12: no
        CHECK(k.answered(9,answerSerial(25,7),t+3100)==std::optional<unsigned>(25));
        CHECK(!k.answered(9,answerSerial(25,7),t+3200));                     // once
        CHECK(!k.answered(12,answerSerial(25,8),t+3000+PendingMs));          // too late
        CHECK(k.pending(t+3000+PendingMs)==0&&!k.answered(9,answerSerial(10,0x777),t+20000));}   // nobody asked
    {   // The helped player: only while his porter is down or caught; one transfusion every 10 s from all senders;
        // each (sender, serial) once; three a minute from one sender.
        Gate g;const uint64_t t=500000;
        CHECK(g.accept(1,1,t,false).find("neither down")!=std::string::npos);
        CHECK(g.accept(1,1,t,true).empty()&&g.accept(1,1,t+20000,true)=="a repeat");
        CHECK(g.accept(2,1,t+9999,true)=="one transfusion every 10 s");     // never stacking, whoever gives
        CHECK(g.accept(2,1,t+10000,true).empty());
        CHECK(g.accept(1,2,t+30000,true).empty()&&g.accept(1,3,t+45000,true).empty()&&g.accept(1,5,t+55000,true)=="at most 3 a minute from one player");
        CHECK(g.accept(1,4,t+60000,true).empty());}                           // a minute after his first
    {   // The gauges: the helped player never above his maximum; the helper never below a quarter of his.
        auto a=transfused(1000,4000);CHECK(a&&a->value==2000&&a->percent==25);
        auto b=transfused(3500,4000);CHECK(b&&b->value==4000&&b->percent==13);
        CHECK(!transfused(4000,4000)&&!transfused(0,0)&&!transfused(5,4)&&!transfused(std::nan(""),4000));
        auto z=transfused(0,4000);CHECK(z&&z->value==1000&&z->percent==25);    // at zero (down): a quarter
        CHECK(donated(4000,4000,25)==std::optional<float>(3000));
        CHECK(donated(2000,4000,25)==std::optional<float>(1000));
        CHECK(donated(1200,4000,25)==std::optional<float>(1000));              // the floor: a quarter
        CHECK(!donated(1000,4000,25)&&!donated(900,4000,25));                  // nothing to take
        CHECK(!donated(4000,4000,0)&&!donated(4000,4000,101)&&!donated(4000,0,25));}
    {   CHECK(givenLine("Ann",25)==u"You gave Ann blood (25%)."&&receivedLine("Bob",13)==u"Bob gave you blood (13%).");
        CHECK(givenLine("",25)==u"You gave a player blood (25%)."&&receivedLine("",25)==u"A player gave you blood (25%).");
        CHECK(receivedLine("<b>Cy</b>",25).find(u'<')==std::u16string::npos);
        CHECK(refusedLine("nobody down or caught within 3 m")==u"Nobody near you is down or caught.");
        CHECK(refusedLine("this porter has less than half his blood")==u"You have too little blood to give.");}
    {   // The actual native guard and one-float writer against the game's layout, including stale snapshots. The live
        // chain (2026-11-22): porter E -> controller C = *(E+0x5460) -> player state P = *(C+0x54a0) -> drag T = *(P+0x8a0),
        // T+0x28 = C, T+0x30 = E, T+0x38 = *(E+0x54c0). E+0x54c8 is the inventory: owned by E, its +0x8a0 null (as live).
        fakemem::Fake f;auto s=f.sampler();const auto b=f.base;
        const uint64_t entity=b+0x6000,player=b+0x8000,state=b+0x9000,controller=b+0xa000,params=b+0xc000,inventory=b+0xe000;
        f.put<uint64_t>(0x6000,b+PorterVtable);f.put<uint64_t>(0x6000+0x5460,controller);f.put<uint64_t>(0x6000+0x54c0,params);
        f.put<uint64_t>(0x6000+0x54c8,inventory);f.put<uint64_t>(0xe000,b+0x3d81a88);f.put<uint64_t>(0xe060,entity);
        f.put<uint64_t>(0xa000,b+ControllerVtable);f.put<uint64_t>(0xa000+0x54a0,player);
        f.put<uint64_t>(0x8000,b+StateVtable);f.put<uint64_t>(0x8030,entity);f.put<uint64_t>(0x8418,controller);f.put<uint64_t>(0x88a0,state);
        f.put<uint64_t>(0x9000,b+PullVtable);f.put<uint64_t>(0x9028,controller);f.put<uint64_t>(0x9030,entity);f.put<uint64_t>(0x9038,params);
        f.put<uint64_t>(0x9130,b+DragRoutine);f.put<uint8_t>(0x9008,1);f.put<uint8_t>(0x9108,4);f.put<uint8_t>(0x910a,4);f.put<uint8_t>(0x9140,3);
        f.put<float>(0x93c8,10);f.put<float>(0xd144,100);f.put<float>(0xd160,20);f.put<float>(0x92c8,1);
        auto a=struggle(s,entity);CHECK(a&&a->before==10&&a->after==30&&a->threshold==100);
        auto before=f.data;unsigned writes=0;
        auto write=[&](uint64_t at,float value){++writes;f.put<float>(at-b,value);return true;};
        CHECK(a&&assist(s,*a,write)&&writes==1);
        auto expected=before;const float thirty=30;std::memcpy(expected.data()+0x93c8,&thirty,4);CHECK(f.data==expected);
        CHECK(!assist(s,*a,write)&&writes==1);f.data=before;
        for(auto off:{0x9008,0x9108,0x910a,0x9140}){const auto old=f.data[off];f.data[off]=0;CHECK(!struggle(s,entity));f.data[off]=old;}
        f.put<uint8_t>(0x910b,1);CHECK(!struggle(s,entity));f.put<uint8_t>(0x910b,0);
        f.put<uint8_t>(0x9008,5);CHECK(!struggle(s,entity));f.put<uint8_t>(0x9008,1);
        for(auto off:{0x6000,0xb460,0xa000,0xf4a0,0x8000,0x8030,0x8418,0xb4c0,0x88a0,0x9000,0x9028,0x9030,0x9038,0x9130}){
            uint64_t old=0;std::memcpy(&old,f.data.data()+off,8);f.put<uint64_t>(off,0);CHECK(!struggle(s,entity));f.put<uint64_t>(off,old);}
        f.put<uint64_t>(0x9028,entity);CHECK(!struggle(s,entity));f.put<uint64_t>(0x9028,controller);   // T+0x28 is C, not E
        f.put<uint64_t>(0x9038,inventory);CHECK(!struggle(s,entity));f.put<uint64_t>(0x9038,params);    // not the porter's parameters
        a=struggle(s,entity);f.put<uint64_t>(0xa000+0x54a0,inventory);CHECK(a&&!assist(s,*a,write)&&writes==1);f.put<uint64_t>(0xa000+0x54a0,player);
        f.blocked=b+0x93c8;CHECK(!struggle(s,entity));f.blocked=0;
        a=struggle(s,entity);f.put<uint8_t>(0x9140,12);CHECK(a&&!assist(s,*a,write)&&writes==1);f.put<uint8_t>(0x9140,3);
        CHECK(assisted(90,100,20,1)==std::optional<float>(100));CHECK(assisted(0,100,100,4)==std::optional<float>(25));
        CHECK(!assisted(0,0,1,1)&&!assisted(100,100,20,1)&&!assisted(-1,100,20,1)&&!assisted(0,100,0,1));
        CHECK(!assisted(0,100,20,0)&&!assisted(0,100,20,5)&&!assisted(0,2e6,20,1));
        CHECK(!assisted(std::nan(""),100,20,1)&&!assisted(0,100,std::nan(""),1));
    }
    if(failures){std::fprintf(stderr,"%u rescue oracle failures\n",failures);return 1;}
    std::puts("rescue oracles passed");return 0;
}
