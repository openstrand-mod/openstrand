// Game-free tests of the lab invulnerability (godmode.h) in fake memory laid out as build 13300582's porter: the entity,
// its parameter and life components, the engine's god-mode object, the BT drag chain and the pinned code.
#include "godmode.h"
#include "rescue.h"
#include "fakexbox.h"
#include <memory>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
#include "../common/test_support.h"
using namespace mod::godmode;
struct World {
    static constexpr uint64_t B=0x140000000,E=0x200000,Params=0x300000,Life=0x310000,G=0x320000;
    static constexpr uint64_t C=0x330000,P=0x340000,T=0x350000,E2=0x360000,Params2=0x370000,Life2=0x380000,Ctx=0x390000,GS=0x3a0000,CM=0x3b0000;
    std::map<uint64_t,unsigned char> bytes;std::function<void(uint64_t)> hook;
    unsigned bloodCalls=0,bloodAtZero=0,eatWrites=0;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    template<class T> T get(uint64_t at){T v{};read(at,&v,sizeof v);return v;}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    bool read(uint64_t at,void* p,size_t n){if(hook)hook(at);for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)
    void porter(uint64_t e,uint64_t params,uint64_t life){
        zero(e,0x5500);put(e,B+mod::game::DSPlayerEntity::Vtable);put(e+mod::game::DSPlayerEntity::ParamComponent,params);put(e+mod::game::DSPlayerEntity::LifeComponent,life);
        zero(params,0x1200);put(params,B+mod::game::DSPlayerParamComponent::Vtable);put(params+mod::game::EntityComponent::Owner,e);put(params+0x1144,100.f);put(params+0x1160,100.f);
        zero(life,0x100);put(life,B+mod::game::DSPlayerLifeComponent::Vtable);put(life+mod::game::EntityComponent::Owner,e);put(life+LifeParams,params);put(life+mod::game::DSPlayerLifeComponent::Blood,900.f);put(life+mod::game::DSPlayerLifeComponent::BloodMax,1000.f);
    }
    World(){
        porter(E,Params,Life);porter(E2,Params2,Life2);
        put(B+GodSlot,G);zero(G,0x40);
        // the BT drag chain (rescue.h): E -> C -> P -> T, back links; the drag idle until a test starts it
        put(E+0x5460,C);zero(C,0x54a8);put(C,B+mod::rescue::ControllerVtable);put(C+0x54a0,P);
        zero(P,0x8a8);put(P,B+mod::rescue::StateVtable);put(P+0x30,E);put(P+0x418,C);put(P+0x8a0,T);
        zero(T,0x400);put(T,B+mod::rescue::PullVtable);put(T+0x28,C);put(T+0x30,E);put(T+0x38,Params);put(T+0x130,B+mod::rescue::DragRoutine);
        put(T+0x108,uint8_t(4));put(T+0x10a,uint8_t(4));put(T+0x140,uint8_t(3));put(T+0x2c8,1.f);
        put(T+DragContext,Ctx);zero(Ctx,0x4c0);put(Ctx+ContextOffset+ContextHandle,mod::game::GameActor::NoActor);   // no catcher holds him
        const std::pair<uint64_t,std::vector<unsigned char>> code[]={
            {0x27400f0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x48,0x8b,0xd9,0x8b,0x88,0xc8,0x05,
                        0x00,0x00,0x0f,0xba,0xe1,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08,
                        0xc5,0xf2,0x5f,0x0d,0x74,0x7e,0x44,0x01,0x0f,0xba,0xe1,0x17}},
            {0x271c20c,{0xf7,0x80,0xc8,0x05,0x00,0x00,0x00,0x00,0x00,0x01}},
            {0x27ed4f0,{0x48,0x8b,0x41,0x50,0x48,0x8b,0x88,0x28,0x04,0x00,0x00,0x48,0x85,0xc9,0x74,0x20}},
            {0x27ed519,{0x41,0x21,0x80,0xb0,0x05,0x00,0x00}},
            {0x2993f4c,{0xf6,0x41,0x08,0x04,0x74,0x06,0x48,0x8b,0x01,0xff,0x50,0x50}},
            {0x26eb6aa,{0x48,0x8b,0x87,0x70,0x53,0x00,0x00,0x48,0x85,0xc0,0x74,0x1c,0x48,0x8b,0x88,0x80,0x00,0x00,0x00,0x48,0x85,0xc9,0x74,0x10}},
            {0x27a6320,{0x48,0x8b,0x81,0xd8,0x00,0x00,0x00,0x48,0x05,0xa0,0x04,0x00,0x00,0xc3}},
            {0x28c6795,{0x44,0x8b,0x48,0x0c,0x41,0x81,0xf9,0xff,0xff,0x1f,0x00}},
            {0x2a2cb91,{0x80,0xb9,0x62,0x02,0x00,0x00,0x00}},
            {0x34f6efe,{0x48,0x8b,0x05,0x4b,0xfb,0x6e,0x04,0x83,0x78,0x24,0x01}}};
        for(auto& c:code)for(size_t i=0;i<c.second.size();++i)put(B+c.first+i,c.second[i]);
        for(unsigned i=0;i<6;++i){put(B+EatBranch+i,EatOriginal[i]);}
        put(B+EatBranch+6,uint16_t(0xcccc));
        put(B+mod::game::DSGameState::Slot,GS);zero(GS,0x20);put(B+mod::game::DSCatcherManager::Slot,CM);zero(CM,0x300);
    }
    Branch branch(){auto s=sampler();return eatBranch(s);}
    void drag(){put(T+8,uint8_t(1));put(T+0x3c8,0.f);}
    void caughtBy(uint32_t handle){put(T+8,uint8_t(1));put(Ctx+ContextOffset+ContextHandle,handle);}
    uint32_t flags(uint64_t params=Params){return get<uint32_t>(params+FlagWord);}
    int32_t godValue(){return get<int32_t>(G+GodField);}
    Api api(){Api a;
        a.word=[this](uint64_t at,uint32_t v){put(at,v);return true;};
        a.setGod=[this](uint64_t at,int32_t v){put(at,v);return true;};
        a.blood=[this](uint64_t life,float v){++bloodCalls;if(!(get<float>(life+mod::game::DSPlayerLifeComponent::Blood)>0))++bloodAtZero;put(life+mod::game::DSPlayerLifeComponent::Blood,v);return true;};
        a.release=[this](uint64_t e){auto s=sampler();return release(s,e,[this](uint64_t at,float v){put(at,v);return true;});};
        a.eat=[this](uint64_t at,const unsigned char* b){++eatWrites;for(unsigned i=0;i<6;++i)put(at+i,b[i]);return true;};
        a.letGo=[this](uint64_t e){auto s=sampler();return letGo(s,e,[this](uint64_t at,uint8_t v){put(at,v);return true;});};
        return a;}
};
Gate open(){return {true,true,true};}
void commands(){
    REQUIRE(parse("godmode on stamp","stamp")==Verb::On&&parse("godmode off stamp\n","stamp")==Verb::Off);
    REQUIRE(parse("godmode stamp","stamp")==Verb::State&&parse("godmode state stamp","stamp")==Verb::State);
    REQUIRE(!parse("godmode on old","stamp")&&!parse("godmode on stamp","")&&!parse("godmode on","stamp"));
    for(auto t:{"godmode yes stamp","godmode on off stamp","bossstate stamp","godmodes on stamp","stamp"})REQUIRE(!parse(t,"stamp"));
    REQUIRE(refusal(open()).empty());
    Gate g=open();g.lab=false;REQUIRE(!refusal(g).empty());
    g=open();g.thread=false;REQUIRE(!refusal(g).empty());
    g=open();g.loaded=false;REQUIRE(!refusal(g).empty());
}
void reading(){
    {World w;auto s=w.sampler();REQUIRE(pins(s));auto p=porter(s,World::E);
     REQUIRE(p&&p->params==World::Params&&p->life==World::Life&&p->flags==0&&p->blood==900.f&&p->full==1000.f);
     auto g=god(s);REQUIRE(g&&g->at==World::G+GodField&&g->value==0);}
    {World w;w.put(World::B+0x271c20c+9,uint8_t(2));auto s=w.sampler();REQUIRE(!pins(s));}             // another build
    {World w;w.put(World::B+0x2993f4c+3,uint8_t(8));auto s=w.sampler();REQUIRE(!pins(s));}
    {World w;w.put(World::E,World::B+0x3d7de48);auto s=w.sampler();REQUIRE(!porter(s,World::E));}      // the resident double, not the porter
    {World w;w.put(World::Params,World::B+0x3d81a88);auto s=w.sampler();REQUIRE(!porter(s,World::E));} // the inventory component
    {World w;w.put(World::Params+mod::game::EntityComponent::Owner,World::E2);auto s=w.sampler();REQUIRE(!porter(s,World::E));}
    {World w;w.put(World::Life+LifeParams,World::Params2);auto s=w.sampler();REQUIRE(!porter(s,World::E));}  // the setter's route differs
    {World w;w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1200.f);auto s=w.sampler();REQUIRE(!porter(s,World::E));}
    {World w;w.put(World::G+GodField,int32_t(-1));auto s=w.sampler();REQUIRE(!god(s));}
    {World w;w.put(World::B+GodSlot,uint64_t(0));auto s=w.sampler();REQUIRE(!god(s));}
}
void onOff(){
    {World w;auto s=w.sampler();Holder h;auto a=w.api();
     Gate g=open();g.lab=false;REQUIRE(!h.on(s,World::E,g,a).empty()&&w.flags()==0&&!h.isOn());
     g=open();g.thread=false;REQUIRE(!h.on(s,World::E,g,a).empty()&&w.flags()==0);
     g=open();g.loaded=false;REQUIRE(!h.on(s,World::E,g,a).empty()&&w.flags()==0);
     REQUIRE(h.on(s,World::E,open(),a).empty()&&h.isOn());
     REQUIRE(w.flags()==Held&&w.godValue()==GodOn&&h.godWrites==1);
     REQUIRE(h.state(s).rfind("on: flags 0x3800000",0)==0);
     REQUIRE(!h.on(s,World::E,open(),a).empty());   // already on
     h.off(s,a,"command");REQUIRE(!h.isOn()&&w.flags()==0&&w.godValue()==GodOff&&h.lastOff=="command");}
    {World w;w.put(World::B+0x27ed519,uint8_t(0x40));auto s=w.sampler();Holder h;auto a=w.api();   // a pin differs: nothing written
     REQUIRE(!h.on(s,World::E,open(),a).empty()&&w.flags()==0&&w.godValue()==GodOff);}
    {World w;w.put(World::E,uint64_t(0));auto s=w.sampler();Holder h;auto a=w.api();
     REQUIRE(!h.on(s,World::E,open(),a).empty()&&w.flags()==0);}
    // Bits the game had before (here NEVER_DEAD and an unrelated bit) stay at off; a god mode above On is left alone.
    {World w;w.put(World::Params+FlagWord,uint32_t(NeverDead|0x10));w.put(World::G+GodField,GodInvulnerable);
     auto s=w.sampler();Holder h;auto a=w.api();
     REQUIRE(h.on(s,World::E,open(),a).empty()&&w.flags()==(Held|0x10)&&w.godValue()==GodInvulnerable&&h.godWrites==0);
     h.off(s,a,"command");REQUIRE(w.flags()==(NeverDead|0x10)&&w.godValue()==GodInvulnerable);}
    // A god value out of the enum is neither read nor raised.
    {World w;w.put(World::G+GodField,int32_t(-1));auto s=w.sampler();Holder h;auto a=w.api();
     REQUIRE(h.on(s,World::E,open(),a).empty()&&w.godValue()==-1&&h.godWrites==0);}
}
void holding(){
    World w;auto s=w.sampler();Holder h;auto a=w.api();std::vector<std::string> logged;
    auto log=[&](const std::string& t){logged.push_back(t);};
    w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);REQUIRE(h.on(s,World::E,open(),a).empty());
    // The game clears NO_DAMAGE and NO_DAMAGE_HIT in some states: set again on the next tick.
    w.put(World::Params+FlagWord,uint32_t(NeverDead|0x40));h.tick(s,World::E,open(),a,log);
    REQUIRE(w.flags()==(Held|0x40)&&h.reasserts==1);
    // Something (here a test write) puts the god mode back to Off: raised again.
    w.put(World::G+GodField,GodOff);h.tick(s,World::E,open(),a,log);REQUIRE(w.godValue()==GodOn);
    // Backup refill: below the maximum, set to it with the game's setter; never at 0 (a death the flags did not stop).
    w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,400.f);h.tick(s,World::E,open(),a,log);
    REQUIRE(w.get<float>(World::Life+mod::game::DSPlayerLifeComponent::Blood)==1000.f&&h.refills==1);
    w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,0.f);const unsigned calls=w.bloodCalls;h.tick(s,World::E,open(),a,log);h.tick(s,World::E,open(),a,log);
    REQUIRE(w.bloodCalls==calls&&w.bloodAtZero==0&&h.deaths==1&&w.get<float>(World::Life+mod::game::DSPlayerLifeComponent::Blood)==0.f);
    w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);
    // A BT drag in its phase 3: progress set to the release threshold, once; the game does the rest.
    w.drag();h.tick(s,World::E,open(),a,log);
    REQUIRE(w.get<float>(World::T+0x3c8)==100.f&&h.releases==1);
    h.tick(s,World::E,open(),a,log);REQUIRE(h.releases==1);   // at the threshold: nothing more
    REQUIRE(h.json(s).find("\"on\":true")!=std::string::npos&&h.json(s).find("\"releases\":1")!=std::string::npos);
}
void release_(){
    {World w;auto s=w.sampler();bool wrote=false;
     REQUIRE(!release(s,World::E,[&](uint64_t,float){wrote=true;return true;})&&!wrote);}   // no drag
    {World w;w.drag();w.put(World::T+0x140,uint8_t(4));auto s=w.sampler();bool wrote=false;   // another phase
     REQUIRE(!release(s,World::E,[&](uint64_t,float){wrote=true;return true;})&&!wrote);}
    // The progress changes between the two reads: nothing written.
    {World w;w.drag();unsigned n=0;w.hook=[&](uint64_t at){if(at==World::T+0x3c8&&++n==2)w.put(World::T+0x3c8,5.f);};
     auto s=w.sampler();REQUIRE(!release(s,World::E,[&](uint64_t at,float v){w.put(at,v);return true;}));
     w.hook=nullptr;REQUIRE(w.get<float>(World::T+0x3c8)==5.f);}
}
void catches(){
    // A catcher's handle in the caught state's drag context: the state's own exit is asked (bit 2), once.
    {World w;w.caughtBy(0xe001);auto s=w.sampler();auto c=caught(s,World::E);REQUIRE(c&&c->state==World::T&&c->handle==0xe001);
     REQUIRE(letGo(s,World::E,[&](uint64_t at,uint8_t v){w.put(at,v);return true;})&&w.get<uint8_t>(World::T+8)==5);
     REQUIRE(!caught(s,World::E)&&!letGo(s,World::E,[&](uint64_t at,uint8_t v){w.put(at,v);return true;}));}
    // No catcher there (cord cutting, the recovery after a catch): the state is left alone.
    for(uint32_t h:{mod::game::GameActor::NoActor,0u}){World w;w.caughtBy(h);auto s=w.sampler();bool wrote=false;
     REQUIRE(!letGo(s,World::E,[&](uint64_t,uint8_t){wrote=true;return true;})&&!wrote&&w.get<uint8_t>(World::T+8)==1);}
    // A broken back link (the slot of another porter): nothing written.
    {World w;w.caughtBy(0xe001);w.put(World::T+0x30,World::E2);auto s=w.sampler();bool wrote=false;
     REQUIRE(!letGo(s,World::E,[&](uint64_t,uint8_t){wrote=true;return true;})&&!wrote);}
    // The handle changes between the two reads: nothing written.
    {World w;w.caughtBy(0xe001);unsigned n=0;const uint64_t at=World::Ctx+ContextOffset+ContextHandle;
     w.hook=[&](uint64_t a){if(a==at&&++n==2)w.put(at,uint32_t(0xe002));};auto s=w.sampler();
     REQUIRE(!letGo(s,World::E,[&](uint64_t a,uint8_t v){w.put(a,v);return true;}));w.hook=nullptr;REQUIRE(w.get<uint8_t>(World::T+8)==1);}
    // In the holder: counted, the fight's catcher untouched (nothing but the porter's state byte is written).
    {World w;auto s=w.sampler();Holder h;auto a=w.api();w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);
     REQUIRE(h.on(s,World::E,open(),a).empty());w.caughtBy(0xe001);h.tick(s,World::E,open(),a,nullptr);
     REQUIRE(h.letGos==1&&w.get<uint8_t>(World::T+8)==5&&h.releases==0);
     h.tick(s,World::E,open(),a,nullptr);REQUIRE(h.letGos==1);
     REQUIRE(h.json(s).find("\"catches_ended\":1")!=std::string::npos);}
    // A spared catch (a placed ghost's fight is its catch): kept, counted once; another catcher's is let go.
    {World w;auto s=w.sampler();Holder h;auto a=w.api();a.spare=[](uint32_t handle){return handle==0xe000;};w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);
     REQUIRE(h.on(s,World::E,open(),a).empty());w.caughtBy(0xe000);h.tick(s,World::E,open(),a,nullptr);h.tick(s,World::E,open(),a,nullptr);
     REQUIRE(h.letGos==0&&h.spared==1&&w.get<uint8_t>(World::T+8)==1);
     w.caughtBy(0xe001);h.tick(s,World::E,open(),a,nullptr);REQUIRE(h.letGos==1&&w.get<uint8_t>(World::T+8)==5);}
}
void eat(){
    // On: the eat branch made unconditional; off: put back. Only the exact original bytes are replaced.
    {World w;auto s=w.sampler();Holder h;auto a=w.api();w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);
     REQUIRE(w.branch()==Branch::Original&&h.on(s,World::E,open(),a).empty()&&w.branch()==Branch::Patched&&h.eatPatches==1);
     REQUIRE(w.get<uint16_t>(World::B+EatBranch+6)==0xcccc);   // the two bytes after it untouched
     for(unsigned i=0;i<6;++i)w.put(World::B+EatBranch+i,EatOriginal[i]);   // someone put it back: patched again
     h.tick(s,World::E,open(),a,nullptr);REQUIRE(w.branch()==Branch::Patched&&h.eatPatches==2);
     h.off(s,a,"command");REQUIRE(w.branch()==Branch::Original);}
    {World w;w.put(World::B+EatBranch+2,uint8_t(0x99));auto s=w.sampler();Holder h;auto a=w.api();
     REQUIRE(h.on(s,World::E,open(),a).empty()&&w.eatWrites==0&&w.branch()==Branch::Other);
     h.tick(s,World::E,open(),a,nullptr);REQUIRE(w.eatWrites==0);}
    // An Annihilation screen (not settled, not a load), an unreadable porter for a moment: still on, still patched.
    {World w;auto s=w.sampler();Holder h;auto a=w.api();w.put(World::Life+mod::game::DSPlayerLifeComponent::Blood,1000.f);std::vector<std::string> logged;
     auto log=[&](const std::string& t){logged.push_back(t);};
     REQUIRE(h.on(s,World::E,open(),a).empty());
     Gate ann=open();ann.loaded=false;w.put(World::GS+8,uint64_t(AnnihilationBit));w.put(World::CM+0x2c0,uint32_t(0x3a83126f));
     h.tick(s,World::E,ann,a,log);h.tick(s,0,ann,a,log);h.tick(s,World::E,ann,a,log);
     REQUIRE(h.isOn()&&w.branch()==Branch::Patched&&h.annihilations==1);
     REQUIRE(logged.size()==1&&logged[0].find("eat branch patched")!=std::string::npos&&logged[0].find("eat path wrote")!=std::string::npos);
     w.put(World::GS+8,uint64_t(0));h.tick(s,World::E,open(),a,log);w.put(World::GS+0x10,uint64_t(AnnihilationBit|GameOverBit));
     h.tick(s,World::E,ann,a,log);REQUIRE(h.annihilations==2&&logged.back().find("Game Over yes")!=std::string::npos);
     Gate load=ann;load.loading=true;h.tick(s,World::E,load,a,log);
     REQUIRE(!h.isOn()&&h.lastOff=="world changed (load)"&&w.branch()==Branch::Original);}
    // The Xbox app's build: the same branch with its own distance; the pinned build's bytes there are neither state.
    {namespace fx=mod::fakexbox;auto img=std::make_unique<fx::Image>();
     auto lay=[&](const unsigned char* b){for(unsigned i=0;i<6;++i)img->mem[img->build(EatBranch)+i]=b[i];return eatBranch(img->sampler);};
     REQUIRE(lay(XboxEatOriginal)==Branch::Original&&lay(XboxEatPatched)==Branch::Patched);
     REQUIRE(lay(EatOriginal)==Branch::Other&&lay(EatPatched)==Branch::Other);}
}
void world(){
    // Off at a world change: another porter, a load, or his parameter component replaced; the old memory is not written.
    for(int k=0;k<3;++k){World w;auto s=w.sampler();Holder h;auto a=w.api();std::vector<std::string> logged;
        auto log=[&](const std::string& t){logged.push_back(t);};
        REQUIRE(h.on(s,World::E,open(),a).empty());w.put(World::Params+FlagWord,uint32_t(0));
        Gate g=open();uint64_t e=World::E;
        if(k==0)e=World::E2;else if(k==1){g.loaded=false;g.loading=true;}else w.put(World::E+mod::game::DSPlayerEntity::ParamComponent,World::Params2);
        if(k==2){w.put(World::Params2+mod::game::EntityComponent::Owner,World::E);w.put(World::Life+LifeParams,World::Params2);}
        h.tick(s,e,g,a,log);
        REQUIRE(!h.isOn()&&h.lastOff.rfind("world changed",0)==0&&w.godValue()==GodOff&&w.branch()==Branch::Original);
        REQUIRE(w.flags()==0&&w.flags(World::Params2)==0);
        h.tick(s,e,open(),a,log);REQUIRE(!h.isOn());}   // without the config key it stays off
    // With the config key: on in the first settled world, off at the load, on again in the next settled world.
    {World w;auto s=w.sampler();Holder h;auto a=w.api();std::vector<std::string> logged;
     auto log=[&](const std::string& t){logged.push_back(t);};h.automatic(true);
     Gate loading=open();loading.loaded=false;loading.loading=true;
     h.tick(s,World::E,loading,a,log);h.tick(s,World::E,loading,a,log);REQUIRE(!h.isOn()&&logged.size()==1);   // one line per reason
     h.tick(s,World::E,open(),a,log);REQUIRE(h.isOn()&&w.flags()==Held);
     h.tick(s,World::E,loading,a,log);REQUIRE(!h.isOn());
     h.tick(s,World::E2,open(),a,log);REQUIRE(h.isOn()&&w.flags(World::Params2)==Held);
     h.automatic(false);h.off(s,a,"command");h.tick(s,World::E2,open(),a,log);REQUIRE(!h.isOn()&&w.flags(World::Params2)==0);}
}
int main(){
    try{commands();reading();onOff();holding();release_();catches();eat();world();}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
    std::cout<<"godmode tests passed\n";return 0;
}
