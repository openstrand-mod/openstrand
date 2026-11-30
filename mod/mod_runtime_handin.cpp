#include "runtime.h"
namespace mod_runtime {
void Runtime::tickHandin(){
    using namespace mod::handin;
    if(handinCommand.empty()||!sampler||!config.gameThread||!dispatchVerified)return;
    if(commandWaiting(handinCommand)){
        auto text=takeCommand(handinCommand,"handin");
        if(!handinLab.command(text,mod::runStamp()))note("HANDIN usage: trace on|off, block N (0..1000), state; stamp last\n");
        else note((native::state(*sampler)+" trace="+std::to_string(handinLab.trace)+" blocks="+std::to_string(handinLab.blocks)+"\n").c_str());
    }
    if(!handinLab.needed()&&!handinArmed)return;
    auto state=mod::ui::read(*sampler,sampler->base,false);
    if(!state.flagsKnown||((state.flags|state.next)&mod::ui::LoadingMask))handinLab.blocks=0;
    bool ok=native::sync(*sampler,handinLab.needed(),handinLab.trace,[this](const Batch& b){return handinLab.decide(b);},
        [this](const std::string& row){note(row.c_str());});
    handinArmed=handinLab.needed()||!ok;
    if(!ok&&!native::healthy())handinLab.reset(); // native logs the failed check once
}
}
