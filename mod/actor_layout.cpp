#include "actor_layout.h"
#include "image.h"
#include <algorithm>
#include <cctype>
#include <cstring>
namespace mod::actorlayout {
namespace {
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL&&!(p&7);}
std::optional<uint64_t> q(const discovery::Sampler& s,uint64_t at){uint64_t v=0;if(!s.read(at,&v,8))return std::nullopt;return v;}
template<class T> std::optional<T> get(const discovery::Sampler& s,uint64_t at){T v{};if(!s.read(at,&v,sizeof v))return std::nullopt;return v;}
bool inImage(mod::ImageBase base,uint64_t at){return at>=base&&base.offset(at)<ImageSpan;}
}
uint64_t actorEntity(const discovery::Sampler& s,uint64_t actor){
    auto ref=q(s,actor+game::GameActor::EntityWeak);
#ifndef MUTANT_ACTOR_LAYOUT_ENTITY
    if(!ref||*ref<game::WeakPtrRTTITarget::Bias||!pointerLike(*ref-game::WeakPtrRTTITarget::Bias))return 0;
#else
    if(!ref)return 0;
#endif
    return *ref-game::WeakPtrRTTITarget::Bias;
}
std::optional<std::string> className(const discovery::Sampler& s,mod::ImageBase base,uint64_t vtable){
    if(!inImage(base,vtable))return std::nullopt;
    auto f=q(s,vtable);if(!f||!inImage(base,*f))return std::nullopt;
    uint8_t code[8]{};if(!s.read(*f,code,8))return std::nullopt;
#ifndef MUTANT_ACTOR_LAYOUT_NAME_CODE
    if(code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return std::nullopt;
#endif
    int32_t rel=0;std::memcpy(&rel,code+3,4);
    const uint64_t desc=*f+7+uint64_t(int64_t(rel));
    if(!inImage(base,desc))return std::nullopt;
    auto p=q(s,desc+game::RTTI::TypeName);if(!p||!inImage(base,*p))return std::nullopt;
    char text[MaxName+1]{};
    // Read the longest prefix that is readable, then take the text up to its end.
    size_t got=0;for(size_t n=MaxName;n>=8;n/=2)if(s.read(*p,text,n)){got=n;break;}
    if(!got)return std::nullopt;
    std::string name(text,size_t(std::find(text,text+got,'\0')-text));
    if(name.empty())return std::nullopt;
    for(char c:name)if(!(std::isalnum(static_cast<unsigned char>(c))||c=='_'||c==':'))return std::nullopt;
    return name;
}
AiState aiState(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    AiState a;
    if(!pointerLike(entity))return a;
    uint32_t n=0;auto array=q(s,entity+game::Entity::Components);
    if(!s.read(entity+game::Entity::ComponentCount,&n,4)||!array||(n&&!pointerLike(*array)))return a;
    for(uint32_t i=0;i<n&&i<MaxComponents;++i){
        auto c=q(s,*array+8*uint64_t(i));if(!c||!pointerLike(*c))continue;
        auto v=q(s,*c);if(!v)continue;
#ifndef MUTANT_ACTOR_LAYOUT_COMPONENT
        if(*v!=base+game::DSAIIndividualComponent::Vtable&&*v!=base+game::AIIndividualComponent::Vtable)continue;
#endif
        a.component=*c;break;}
    if(!a.component)return a;
    a.ai=q(s,*a.component+game::AIIndividualComponent::Ai);
    if(!a.ai||!pointerLike(*a.ai))return a;
    a.alert=get<int32_t>(s,*a.ai+AiAlert);a.wanted=get<int32_t>(s,*a.ai+AiWanted);a.target=q(s,*a.ai+AiTarget);
    return a;
}
}
