#pragma once
// Feature-module hot reload (docs/design/hot-reload.md): the file names. Shared by the mod (which stages a copy of the
// feature module before loading it) and the lab proxy (which trusts exactly the staged copies of this process).
// No Windows, game or library dependency beyond the C++ standard library.
//
// A loaded DLL is locked on Windows, so the loader never loads the file a build or the kit writes: it copies it first
// to `modfeat-<stamp>-<generation>.dll` in the mod folder, where <stamp> is the process's run stamp ("<pid>-<16 hex
// digits of its creation time>", timing.h runStamp) and <generation> counts loads in this process from 1. The source
// named by `reload NAME` is a plain file name in the mod folder: no folder, no drive, no `..`.
#include <cstdint>
#include <string>
#include <vector>
namespace mod::hotload {
constexpr const char* DefaultSource="modfeat.dll";
constexpr size_t MaxSourceName=64;
inline bool stampOk(const std::string& s) {
    // "<pid>-<16 hex>": the run stamp of timing.h and of the proxy.
    const auto dash=s.find('-');
    if(dash==std::string::npos||dash==0||dash>10||s.size()!=dash+1+16)return false;
    for(size_t i=0;i<dash;++i)if(s[i]<'0'||s[i]>'9')return false;
    for(size_t i=dash+1;i<s.size();++i){const char c=s[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;}
    return true;
}
inline std::string stagedName(const std::string& stamp,uint64_t generation) {
    return "modfeat-"+stamp+"-"+std::to_string(generation)+".dll";
}
// The generation of a staged copy of THIS process (stamp), 0 for any other name. Case-insensitive like the file system
// (the proxy compares canonical, lower-case paths).
inline uint64_t stagedGeneration(const std::string& raw,const std::string& stamp) {
    std::string name;name.reserve(raw.size());
    for(char c:raw)name+=char((c>='A'&&c<='Z')?c-'A'+'a':c);
    const std::string head="modfeat-"+stamp+"-",tail=".dll";
    if(!stampOk(stamp)||name.size()<=head.size()+tail.size()||name.compare(0,head.size(),head)!=0||
       name.compare(name.size()-tail.size(),tail.size(),tail)!=0)return 0;
    const auto digits=name.substr(head.size(),name.size()-head.size()-tail.size());
    if(digits.empty()||digits.size()>9||digits[0]=='0')return 0;
    uint64_t n=0;for(char c:digits){if(c<'0'||c>'9')return 0;n=n*10+uint64_t(c-'0');}
    return n;
}
// A staged copy of any process (`modfeat-<stamp>-<n>.dll`): what the loader may delete once it is not loaded.
inline bool anyStaged(const std::string& name,std::string* stamp=nullptr) {
    const std::string head="modfeat-";
    if(name.size()<head.size()+4||name.compare(0,head.size(),head)!=0)return false;
    const auto last=name.rfind('-');
    if(last==std::string::npos||last<=head.size())return false;
    const auto s=name.substr(head.size(),last-head.size());
    if(!stampOk(s)||!stagedGeneration(name,s))return false;
    if(stamp)*stamp=s;
    return true;
}
// `reload NAME`: a plain file name in the mod folder that starts with "modfeat" and ends with ".dll" (".so" in the
// game-free host test), letters, digits, '-', '_' and '.' only, never "..".
inline bool sourceName(const std::string& name) {
#ifdef MUTANT_HOTLOAD_NAME_ANY
    return !name.empty();
#else
    if(name.empty()||name.size()>MaxSourceName||name.compare(0,7,"modfeat")!=0||name.find("..")!=std::string::npos)return false;
    for(char c:name)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'))return false;
    auto ends=[&](const char* t){const std::string s=t;return name.size()>s.size()&&name.compare(name.size()-s.size(),s.size(),s)==0;};
    return ends(".dll")||ends(".so");
#endif
}
// Staged copies in `names` (a folder listing) that may be deleted: every staged copy except the one loaded (keep).
inline std::vector<std::string> staleStaged(const std::vector<std::string>& names,const std::string& keep) {
    std::vector<std::string> out;
    for(const auto& n:names)if(n!=keep&&anyStaged(n))out.push_back(n);
    return out;
}
}
