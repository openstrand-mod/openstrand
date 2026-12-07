// actor_layout.h on fake memory: an actor's entity through its weak link, class names by the game's reflection, and
// the AI state an entity's AI component leads to.
#define TEST_LABEL "actor_layout"
#include "actor_layout.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::actorlayout;
namespace game=mod::game;
namespace {
constexpr uint64_t Image=0x140000000ULL,Heap=0x20000000ULL;
constexpr uint64_t PorterVt=0x3d7d0d8,BadVt=0x3e00000,DecoyVt=0x3dd9750;
struct World:testsup::Memory {
    uint64_t cursor=0x5000000;
    mod::discovery::Sampler sampler(){
        mod::discovery::Sampler s(reader(),Image);
        s.sections.push_back({Image+0x1000,0x3b00000,true});s.sections.push_back({Image+0x3b01000,0x6000000,false});
        return s;}
    // A class the way the game reflects it: vtable slot 0 = `lea rax,[rip+desc]; ret`, desc+0x40 -> its name.
    void cls(uint64_t vt,const char* name,uint8_t op=0x8d){
        const uint64_t fn=cursor,desc=cursor+0x20,text=cursor+0x80;cursor+=0x100;
        put<uint64_t>(Image+vt,Image+fn);
        put<uint8_t>(Image+fn,0x48);put<uint8_t>(Image+fn+1,op);put<uint8_t>(Image+fn+2,0x05);put<int32_t>(Image+fn+3,int32_t(desc-(fn+7)));put<uint8_t>(Image+fn+7,0xc3);
        put<uint64_t>(Image+desc+game::RTTI::TypeName,Image+text);
        char padded[MaxName]{};std::strncpy(padded,name,MaxName-1);put_bytes(Image+text,padded,MaxName);}
};
void names(){
    World w;w.cls(PorterVt,"DSPlayerEntity");w.cls(BadVt,"NotAClass",0x8b);auto s=w.sampler();
    CHECK(className(s,Image,Image+PorterVt)==std::optional<std::string>("DSPlayerEntity"));
    CHECK(!className(s,Image,Image+BadVt));                   // slot 0 is a load, not the reflection getter
    CHECK(!className(s,Image,Heap+0x1000));                   // not in the image
    CHECK(!className(s,Image,Image+0x3f00000));               // nothing there
}
void entities(){
    World w;auto s=w.sampler();const uint64_t actor=Heap+0x40000,entity=Heap+0x5000;
    CHECK(actorEntity(s,actor)==0);                           // unreadable
    w.put<uint64_t>(actor+game::GameActor::EntityWeak,entity+game::WeakPtrRTTITarget::Bias);CHECK(actorEntity(s,actor)==entity);
    w.put<uint64_t>(actor+game::GameActor::EntityWeak,0);CHECK(actorEntity(s,actor)==0);                       // no body
    w.put<uint64_t>(actor+game::GameActor::EntityWeak,0x10);CHECK(actorEntity(s,actor)==0);                    // below the bias
    w.put<uint64_t>(actor+game::GameActor::EntityWeak,entity+game::WeakPtrRTTITarget::Bias+4);CHECK(actorEntity(s,actor)==0);   // not a pointer
}
void minds(){
    World w;auto s=w.sampler();
    const uint64_t mule=Heap+0x5000,array=Heap+0xa800,decoy=Heap+0xb400,comp=Heap+0xb800,ai=Heap+0x10000,decoyAi=Heap+0x30000;
    CHECK(!aiState(s,Image,mule).component);                  // no components read
    w.put<uint32_t>(mule+game::Entity::ComponentCount,2);w.put<uint64_t>(mule+game::Entity::Components,array);
    w.put<uint64_t>(array,decoy);w.put<uint64_t>(array+8,comp);
    // A decoy component first (another class with an AI-like layout), then the AI component.
    w.put<uint64_t>(decoy,Image+DecoyVt);w.put<uint64_t>(decoy+game::AIIndividualComponent::Ai,decoyAi);
    w.put<int32_t>(decoyAi+AiAlert,7);
    w.put<uint64_t>(comp,Image+game::DSAIIndividualComponent::Vtable);w.put<uint64_t>(comp+game::AIIndividualComponent::Ai,ai);
    w.put<int32_t>(ai+AiAlert,2);w.put<int32_t>(ai+AiWanted,3);w.put<uint64_t>(ai+AiTarget,Heap+0x7000);
    auto a=aiState(s,Image,mule);
    CHECK(a.component==std::optional<uint64_t>(comp)&&a.ai==std::optional<uint64_t>(ai));
    CHECK(a.alert==std::optional<int32_t>(2)&&a.wanted==std::optional<int32_t>(3)&&a.target==std::optional<uint64_t>(Heap+0x7000));
    // The base class counts too.
    w.put<uint64_t>(comp,Image+game::AIIndividualComponent::Vtable);CHECK(aiState(s,Image,mule).alert==std::optional<int32_t>(2));
    // No AI component: nothing read.
    w.put<uint64_t>(comp,Image+DecoyVt);a=aiState(s,Image,mule);CHECK(!a.component&&!a.alert);
    CHECK(!aiState(s,Image,0x10).component);                  // not a pointer
}
}
int main(){
    names();entities();minds();
    if(failures){std::fprintf(stderr,"actor_layout oracle: %u failures\n",failures);return 1;}
    std::puts("actor_layout oracle: PASS");return 0;
}
