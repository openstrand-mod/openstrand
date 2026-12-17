#include "signals.h"
#include "image.h"
#include "codepins.h"
#include "gamelayout.h"
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <vector>
namespace mod::signals {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
}
std::optional<uint32_t> readScanCount(const discovery::Sampler& s,uint64_t entity){
    uint64_t state=0,owner=0;uint32_t phase=0,count=0;
    if(!entity||!q(s,entity+game::DSPlayerEntity::InventoryComponent,state)||!state||!q(s,state+game::DSPlayerInventoryComponent::Owner,owner))return std::nullopt;
#ifndef MUTANT_SIGNALS_SCAN_OWNER
    if(owner!=entity)return std::nullopt;
#endif
    if(!s.read(state+game::DSPlayerInventoryComponent::ScanState,&phase,4)||phase>8||!s.read(state+game::DSPlayerInventoryComponent::ScanCount,&count,4))return std::nullopt;
    return count;
}
std::u16string label(const std::u16string& name,const Vitals* v){
    std::u16string out=name;if(!v)return out;
    auto number=[&](char16_t letter,uint8_t p){if(p==Unknown)return;out+=out.size()==name.size()?u"  ":u" ";out+=letter;
        auto digits=std::to_string(unsigned(p));out.append(digits.begin(),digits.end());};
    number(u'B',v->blood);number(u'S',v->stamina);
    if(v->overloaded)out+=u" heavy";
    if(v->unsteady)out+=u" unsteady";
    return out;
}
const std::u16string& LabelPacer::text(uint64_t now,const std::u16string& name,const Vitals* v){
    auto want=label(name,v);
    if(have_&&want==text_)return text_;
#ifndef MUTANT_SIGNALS_LABEL_GAP
    if(have_&&name==name_&&now>=at_&&now-at_<GapMs)return text_;
#endif
    have_=true;name_=name;text_=std::move(want);at_=now;return text_;
}
VoiceApi nativeVoiceApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native voice API requires Windows");
#else
    const uint64_t bodyVtable=game::DSPlayerAKukanEntity::Vtable;   // the partner body's class
    static const codepins::Table pins={{"voice play",0x273bb10,{0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xb8,0x00,0x00,0x00,0x48,0x8b,0x05,0x09,0x55,0x82,0x02,0x48},
        // Xbox app build (0x27cee80; DSPlayerEntity_sExportedPlayAkukanVoice 0x27ca440 jumps to it as on Steam): rbp/rdi pushed,
        // a 0xd8 frame; the same (body rcx, index edx) call and the same +0x790 lock. Three other functions share its first 26
        // bytes: the pin runs to the lock's lea.
        {{"xbox",{0x4c,0x8b,0xdc,0x55,0x57,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xd8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x17,0x49,0x89,0x5b,0x18,0x48,0x8d,0xb9,0x90,0x07,0x00,0x00}}}}};
    static codepins::Once checked;checked.require(s,pins,"voice");
    auto play=reinterpret_cast<void(*)(uint64_t,int32_t)>(s.base+pins[0].rva);auto* sp=&s;const uint64_t vtable=s.base+bodyVtable;
    VoiceApi a;
    a.play=[play,sp,vtable](uint64_t body,unsigned index){
        uint64_t v=0;if(!body||index>=VoiceContainers||!sp->read(body,&v,8)||v!=vtable)return false;
        play(body,int32_t(index));return true;};   // the game checks the container count and its sentence count itself
    return a;
#endif
}
}
