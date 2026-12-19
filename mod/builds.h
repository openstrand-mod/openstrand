#pragma once
// The executables the mod runs in (docs/design/epic.md): the pinned Steam ds.exe, whose RVAs every source names, and each
// build mapped onto it by tools/buildmap.py. Any other executable is refused, as before.
#include "buildmap_epic.h"
#include "buildmap_xbox.h"
#include "discovery_options.h"
#include <string>

namespace mod::image {
struct Known { bool known=false; const Map* map=nullptr; const char* name=""; };
inline const Map* const Mapped[]={&EpicMap,&XboxMap};
inline Known identify(const std::string& sha256) {
    if(sha256==discovery::PinnedHash)return {true,nullptr,"steam"};
#ifndef MUTANT_BUILDS_ANY
    for(const Map* m:Mapped)if(sha256==m->sha256)return {true,m,m->name};
    return {};
#else
    return {true,Mapped[0],Mapped[0]->name};
#endif
}
// The Xbox app package (name_version) whose game build the mod runs in, for the launcher and Setup, which cannot read
// its encrypted ds.exe (docs/design/xbox.md). None yet: the mod knows the Xbox app's build (another compile, mapped by
// structure: buildmap_xbox.h), but its features are not yet verified on it, so the launcher and Setup do not offer it.
inline constexpr const char* XboxPackage="";
// The package buildmap_xbox.h is made from: what a test start (--dev-direct) accepts while XboxPackage names none.
inline constexpr const char* XboxMappedPackage="KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0";
// The store a build belongs to, for the log and the launcher's words ("steam", "epic"; "" for an unknown one).
inline const char* storeOf(const std::string& sha256) {return identify(sha256).name;}
}
