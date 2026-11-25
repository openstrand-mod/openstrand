// The lab proxy's trust in staged feature modules (feature_module.h). Mutants: MUTANT_FEATURE_MODULE_PLAYER (the
// player proxy trusts them too), _ANY_FOLDER (a staged name anywhere), _ANY_PROCESS (another process's copy).
#include "feature_module.h"
#include <cstdio>
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"feature module oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
int main() {
    using redirect::feature_module_trusted;
    const std::string stamp="5120-01dc5f0e1a2b3c4d";
    const std::wstring mod=L"c:\\coop\\lab\\copy\\redirect-data\\mod";
    const std::wstring staged=mod+L"\\modfeat-5120-01dc5f0e1a2b3c4d-3.dll";
    CHECK(feature_module_trusted(true,staged,mod,stamp));
    CHECK(!feature_module_trusted(false,staged,mod,stamp));                                       // player proxy
    CHECK(!feature_module_trusted(true,L"c:\\coop\\lab\\copy\\redirect-data\\modfeat-5120-01dc5f0e1a2b3c4d-3.dll",mod,stamp));
    CHECK(!feature_module_trusted(true,L"c:\\users\\x\\downloads\\modfeat-5120-01dc5f0e1a2b3c4d-3.dll",mod,stamp));
    CHECK(!feature_module_trusted(true,mod+L"\\sub\\modfeat-5120-01dc5f0e1a2b3c4d-3.dll",mod,stamp));
    CHECK(!feature_module_trusted(true,mod+L"\\modfeat-5121-01dc5f0e1a2b3c4d-3.dll",mod,stamp));   // another process
    CHECK(!feature_module_trusted(true,mod+L"\\modfeat.dll",mod,stamp));                           // the unstaged source
    CHECK(!feature_module_trusted(true,mod+L"\\mod.dll",mod,stamp));
    CHECK(!feature_module_trusted(true,mod+L"mx\\modfeat-5120-01dc5f0e1a2b3c4d-3.dll",mod,stamp)); // a sibling folder
    CHECK(!feature_module_trusted(true,L"",mod,stamp));CHECK(!feature_module_trusted(true,staged,L"",stamp));
    CHECK(!feature_module_trusted(true,staged,mod,""));
    if(failures){std::fprintf(stderr,"feature module: %d failure(s)\n",failures);return 1;}
    std::puts("feature module trust: lab proxy only, this process's staged copies in the mod folder only");
    return 0;
}
