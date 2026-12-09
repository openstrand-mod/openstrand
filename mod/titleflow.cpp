#include "titleflow.h"
#include <cctype>
namespace mod::titleflow {
std::optional<Spec> parse(const std::string& s){
    size_t i=0;auto num=[&](uint32_t most)->std::optional<uint32_t>{
        if(i>=s.size()||!std::isdigit((unsigned char)s[i]))return std::nullopt;
        uint64_t v=0;while(i<s.size()&&std::isdigit((unsigned char)s[i])){v=v*10+uint64_t(s[i]-'0');if(v>most)return std::nullopt;++i;}
        return uint32_t(v);};
    while(i<s.size()&&s[i]==' ')++i;
    auto t=num(15);if(!t)return std::nullopt;
    if(i>=s.size()||(s[i]!=' '&&s[i]!=','))return std::nullopt;
    while(i<s.size()&&(s[i]==' '||s[i]==','))++i;
    auto n=num(999);if(!n)return std::nullopt;
    while(i<s.size()&&s[i]==' ')++i;
    if(i!=s.size())return std::nullopt;
    return Spec{*t,*n};
}
bool skipSplash(bool enabled,int state,int next,bool dialogOpen){
#ifndef MUTANT_TITLEFLOW_ENABLED
    if(!enabled)return false;
#endif
    return state==0&&next==1&&!dialogOpen;
}
}
