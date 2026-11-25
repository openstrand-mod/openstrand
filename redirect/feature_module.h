#pragma once
// The lab proxy's one extra trusted module (docs/design/hot-reload.md): a staged copy of the reloadable feature module
// that the mod loads in THIS process, `<instance>\mod\modfeat-<run stamp>-<n>.dll` (mod/hotload_name.h). Only the lab
// proxy (d3dcompiler_47.dll) admits it; the player proxy (avrt.dll, COOP_PROXY_AVRT) and release builds never do.
// Exact folder, exact name pattern, this process's stamp: another process's copy, a copy in another folder or a
// file named like it anywhere else stays under the ordinary module policy. Pure: no Windows dependency.
#include "../mod/hotload_name.h"
#include <string>
namespace redirect {
constexpr bool feature_module_build() {
#if defined(COOP_PROXY_AVRT) || defined(COOP_RELEASE)
    return false;
#else
    return true;
#endif
}
// canonicalPath and canonicalModFolder as redirect::canonical returns them (lower case, backslashes, no trailing one).
inline bool feature_module_trusted(bool labBuild,const std::wstring& canonicalPath,const std::wstring& canonicalModFolder,const std::string& stamp) {
#ifdef MUTANT_FEATURE_MODULE_PLAYER
    labBuild=true;
#endif
    if(!labBuild||canonicalPath.empty()||canonicalModFolder.empty()||stamp.empty())return false;
    const auto n=canonicalModFolder.size();
#ifndef MUTANT_FEATURE_MODULE_ANY_FOLDER
    if(canonicalPath.size()<=n+1||canonicalPath.compare(0,n,canonicalModFolder)!=0||canonicalPath[n]!=L'\\')return false;
    const auto file=canonicalPath.substr(n+1);
#else
    const auto file=canonicalPath.substr(canonicalPath.find_last_of(L'\\')+1);
#endif
    if(file.find(L'\\')!=std::wstring::npos)return false;
    std::string name;
    for(wchar_t c:file){if(c<32||c>126)return false;name+=char(c);}
#ifdef MUTANT_FEATURE_MODULE_ANY_PROCESS
    std::string other;return mod::hotload::anyStaged(name,&other);
#else
    return mod::hotload::stagedGeneration(name,stamp)!=0;
#endif
}
}
