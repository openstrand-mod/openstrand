#pragma once
// The executables the mod runs in (docs/design/epic.md): the pinned Steam ds.exe, whose RVAs every source names, and each
// build mapped onto it by tools/buildmap.py. Any other executable is refused, as before.
#include "buildmap_epic.h"
#include "discovery_options.h"
#include <string>

namespace mod::image {
struct Known { bool known=false; const Map* map=nullptr; const char* name=""; };
inline const Map* const Mapped[]={&EpicMap};
inline Known identify(const std::string& sha256) {
    if(sha256==discovery::PinnedHash)return {true,nullptr,"steam"};
#ifndef MUTANT_BUILDS_ANY
    for(const Map* m:Mapped)if(sha256==m->sha256)return {true,m,m->name};
    return {};
#else
    return {true,Mapped[0],Mapped[0]->name};
#endif
}
// The store a build belongs to, for the log and the launcher's words ("steam", "epic"; "" for an unknown one).
inline const char* storeOf(const std::string& sha256) {return identify(sha256).name;}
}
