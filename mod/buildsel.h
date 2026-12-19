#pragma once
// Which game build is running, for the few places where another compile needs its own code rather than its own bytes
// (codepins.h Pin::builds covers bytes; image.h's map covers places): the Xbox app's build inlines, reorders and
// re-registers code, so a patch may need other sites or values there (docs/design/xbox.md).
#include "discovery.h"
#include "image.h"
#include <cstring>
namespace mod::buildsel {
// The running build's map name ("epic", "xbox"), "" on the pinned build (and the tests' fake images without a map).
inline const char* name(const image::Base& b){const auto* m=b.map();return m&&m->name?m->name:"";}
inline const char* name(const discovery::Sampler& s){return name(s.base);}
inline bool xbox(const image::Base& b){return std::strcmp(name(b),"xbox")==0;}
inline bool xbox(const discovery::Sampler& s){return xbox(s.base);}
// The object the mission record functions (0x333b210, 0x333b890) take first, from the mission system's record table (system +
// DSMissionSystem::Records): the pinned build's take the table, the Xbox build's the mission system itself and add the 0xa8.
inline uint64_t missionRecordsThis(const image::Base& base,uint64_t records){
#ifndef MUTANT_BUILDSEL_RECORDS_TABLE
    return records&&xbox(base)?records-0xa8:records;
#else
    (void)base;return records;
#endif
}
}
