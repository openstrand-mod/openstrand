#include "group_features.h"
#include "core.h"
#include "strand.h"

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

namespace {
unsigned metres(const std::string& v,unsigned fallback){
    if(v.empty()||v.size()>5||v.find_first_not_of("0123456789")!=std::string::npos)return fallback;
    auto n=unsigned(std::stoul(v));return n>BodyMetresMax?fallback:n;
}
}
GroupChoices groupChoicesFromIni(const std::string& ini) {
    GroupChoices c;
    auto flag=[&](const char* key){return strand::iniGet(ini,"launcher",key)=="1";};
    c.storyCases=flag("share_story_cases");
    if(strand::iniGet(ini,"launcher","story_take_cases")=="share")c.storyTake="share";
    if(strand::iniGet(ini,"launcher","story_finish")=="together")c.storyFinish="together";
    auto last=strand::iniGet(ini,"launcher","story_last_case"),delivered=strand::iniGet(ini,"launcher","story_delivered_cargo");
    if(last=="always")c.storyLast=last;
    if(delivered=="keep")c.storyDelivered=delivered;
    auto skip=strand::iniGet(ini,"launcher","cutscene_skip");
    if(skip=="majority"||skip=="all"||skip=="host")c.cutsceneSkip=skip;
    auto vote=strand::iniGet(ini,"launcher","cutscene_vote_seconds");
    if(!vote.empty()&&vote.size()<=3&&vote.find_first_not_of("0123456789")==std::string::npos){auto n=unsigned(std::stoul(vote));if(n>=CutsceneVoteMin&&n<=CutsceneVoteMax)c.cutsceneVote=n;}
    c.spectate=flag("spectate");c.storyBosses=flag("group_bosses");c.hostFights=flag("host_fights");c.joinFights=flag("join_fights");
    c.enemyPositions=flag("group_enemy_positions");
    c.bodyDetail=metres(strand::iniGet(ini,"launcher","body_detail_metres"),c.bodyDetail);
    c.bodyHide=metres(strand::iniGet(ini,"launcher","body_hide_metres"),c.bodyHide);
    return c;
}
std::vector<std::pair<std::string,std::string>> groupChoicesPairs(const GroupChoices& c) {
    auto b=[](bool v){return std::string(v?"1":"0");};
    return {{"share_story_cases",b(c.storyCases)},{"story_take_cases",c.storyTake},{"story_finish",c.storyFinish},{"story_last_case",c.storyLast},{"story_delivered_cargo",c.storyDelivered},
            {"cutscene_skip",c.cutsceneSkip},{"cutscene_vote_seconds",std::to_string(c.cutsceneVote)},
            {"spectate",b(c.spectate)},{"group_bosses",b(c.storyBosses)},{"host_fights",b(c.hostFights)},{"join_fights",b(c.joinFights)},
            {"group_enemy_positions",b(c.enemyPositions)},
            {"body_detail_metres",std::to_string(c.bodyDetail)},{"body_hide_metres",std::to_string(c.bodyHide)}};
}
std::string groupChoicesConfig(const Session& s) {
    if(s.group==Group::None)return {};
    const auto& c=s.choices;
    std::string json;
    // group_orders (and group_enemies) are written with the server's notice token: without it a choice that needs them
    // is left out. Other players drawn (`others`) is 0 when the player chose to draw none.
    bool token=!s.noticeToken.empty(),others=s.othersDrawn>0;
#ifndef MUTANT_CHOICES_STORY_CASES
    if(c.storyCases&&token) {
        json+=",\"share_story_cases\":true";
#ifndef MUTANT_CHOICES_STORY_OPTIONS
#ifndef MUTANT_CHOICES_STORY_TAKE
        json+=",\"story_take_cases\":\""+std::string(c.storyTake=="share"?"share":"keep")+"\"";
#endif
#ifndef MUTANT_CHOICES_STORY_FINISH
        json+=",\"story_finish\":\""+std::string(c.storyFinish=="together"?"together":"each")+"\"";
#endif
        json+=",\"story_last_case\":\""+std::string(c.storyLast=="always"?"always":"delivered")+"\"";
        json+=",\"story_delivered_cargo\":\""+std::string(c.storyDelivered=="keep"?"keep":"remove")+"\"";
#endif
    }
#endif
    // Shared cutscenes: with the server's notice token only (the mod refuses them without it); the defaults are not written.
#ifndef MUTANT_CHOICES_CUTSCENE
    if(token) {
        const GroupChoices dflt;
        if(c.cutsceneSkip!=dflt.cutsceneSkip&&(c.cutsceneSkip=="majority"||c.cutsceneSkip=="all"||c.cutsceneSkip=="host"))json+=",\"cutscene_skip\":\""+c.cutsceneSkip+"\"";
        if(c.cutsceneVote!=dflt.cutsceneVote&&c.cutsceneVote>=CutsceneVoteMin&&c.cutsceneVote<=CutsceneVoteMax)json+=",\"cutscene_vote_seconds\":"+std::to_string(c.cutsceneVote);
    }
#else
    if(token)json+=",\"cutscene_skip\":\""+c.cutsceneSkip+"\",\"cutscene_vote_seconds\":"+std::to_string(c.cutsceneVote);
#endif
#ifndef MUTANT_CHOICES_NEEDS
    if(c.spectate&&others)json+=",\"spectate\":true";
    if(c.storyBosses&&others)json+=",\"group_bosses\":true";
    if(c.enemyPositions&&others&&token)json+=",\"group_enemy_positions\":true";
#else
    if(c.spectate)json+=",\"spectate\":true";
    if(c.storyBosses)json+=",\"group_bosses\":true";
    if(c.enemyPositions)json+=",\"group_enemy_positions\":true";
#endif
    if(c.hostFights)json+=",\"host_fights\":true";
    if(c.joinFights)json+=",\"join_fights\":true";
#ifndef MUTANT_CHOICES_BODY_DEFAULT
    GroupChoices dflt;
    if(c.bodyDetail!=dflt.bodyDetail&&c.bodyDetail<=BodyMetresMax)json+=",\"body_detail_metres\":"+std::to_string(c.bodyDetail);
    if(c.bodyHide!=dflt.bodyHide&&c.bodyHide<=BodyMetresMax)json+=",\"body_hide_metres\":"+std::to_string(c.bodyHide);
#else
    json+=",\"body_detail_metres\":"+std::to_string(c.bodyDetail)+",\"body_hide_metres\":"+std::to_string(c.bodyHide);
#endif
    return json;
}
}
