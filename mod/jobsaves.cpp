#include "jobsaves.h"
#include "codepatch.h"
#include "discovery.h"
#include "image.h"
namespace mod::jobsaves {
namespace {std::atomic<uint64_t> saves{0},leftOut{0};}
Kept& kept(){static Kept k;return k;}
Stats stats(){return {saves.load(std::memory_order_relaxed),leftOut.load(std::memory_order_relaxed)};}
#ifdef _WIN32
namespace {
using WriteFn=void(*)(uint8_t*,void*,const uint8_t*);
WriteFn original=nullptr;
void writeRecord(uint8_t* manager,void* stream,const uint8_t* record){
    const uint8_t* table=manager+mod::game::DSBaggage2Manager::Records;
    if(record==table){saves.fetch_add(1,std::memory_order_relaxed);leftOut.store(0,std::memory_order_relaxed);}
    const auto* r=kept().instead(table,record);
    if(r!=record)leftOut.fetch_add(1,std::memory_order_relaxed);
    original(manager,stream,r);
}
}
std::string install(discovery::Sampler& s){
    static codepatch::Group group("job saves");
    if(group.live())return {};
    const uint64_t call=s.base+WriteSite,fn=s.base+Write;
    if(image::unmapped(call)||image::unmapped(fn))return "not known in this game build";
    static auto* thunk=codepatch::arena().put(codepatch::jump(codepatch::Jump::Ind14,0,reinterpret_cast<uint64_t>(&writeRecord)));
    if(!thunk)return "no room for it near the game";
    original=reinterpret_cast<WriteFn>(fn);
    std::string why;
    if(!group.apply({codepatch::code("cargo save call",call,codepatch::jump(codepatch::Jump::Call5,call,reinterpret_cast<uint64_t>(thunk)),codepatch::jump(codepatch::Jump::Call5,call,fn))},why))return why;
    return {};
}
#else
std::string install(discovery::Sampler&){return "needs the game";}
#endif
}
