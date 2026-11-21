#include "group_features.h"
#include "core.h"

namespace launcher {
std::string groupFeaturesConfig(const Session& s) {
#ifndef MUTANT_GROUP_FEATURES_ALWAYS
    if(!s.newGroupFeatures)return {};
#endif
    if(s.group==Group::None)return {};
    std::string json;
    // The launcher's group config always has game_thread, puppet_probe and online_server, and no peer.
    // Older servers may give no notice token: relay-only features still work there.
    if(!s.noticeToken.empty()){
#ifndef MUTANT_GROUP_NO_LOST_CARGO_NOTICES
        json+=",\"lost_cargo_notices\":true";
#endif
#ifndef MUTANT_GROUP_NO_MATERIALS
        json+=",\"group_materials\":true";
#endif
#ifndef MUTANT_GROUP_NO_SIGNS
        json+=",\"group_signs\":true";
#endif
    }
#ifndef MUTANT_GROUP_PAIRS
    if(s.othersDrawn){
#ifndef MUTANT_GROUP_NO_SIGNALS
        json+=",\"group_signals\":true";
#ifndef MUTANT_GROUP_NO_SHOUT
        json+=",\"group_shout\":true";
#endif
#endif
#ifndef MUTANT_GROUP_NO_RESCUE
        json+=",\"group_rescue\":true";
#endif
        if(!s.noticeToken.empty()){
#ifndef MUTANT_GROUP_NO_HANDOVER
            json+=",\"group_handover\":true";
#ifndef MUTANT_GROUP_NO_HANDOVER_KEY
            json+=",\"handover_key\":72";   // H, the mod's default; distinct from rescue N and passenger J
#endif
#endif
        }
    }
#endif
    return json;
}
}
