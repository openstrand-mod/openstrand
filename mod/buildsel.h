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
// The mission record lookups (0x333b210, 0x333b890) take the record table (mission system + 0xa8) on the pinned build and
// the mission system itself on the Xbox build, which adds its own table offset (0x66710 against 0x66668) inside.
inline uint64_t missionRecordsThis(const image::Base& b,uint64_t records){return xbox(b)?records-0xa8:records;}
inline uint64_t missionRecordsThis(const discovery::Sampler& s,uint64_t records){return missionRecordsThis(s.base,records);}
}
