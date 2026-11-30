#pragma once
#include <string>
#include <utility>
#include <vector>

namespace launcher {
struct Session;
// Additional group-play config keys, enabled by the player's experimental setting.
// Token readers need the notice token; body interactions need the broadcast relay and visible players.
std::string groupFeaturesConfig(const Session&);

// The player's choices on the Group settings page (docs/reference/launcher-options.md). They apply to group play only;
// each is off, or at the mod's own default, until the player changes it. A choice that needs a part of group play the
// session does not have (other players drawn, the server's notice token) is left out of the config, never refused.
struct GroupChoices {
    bool storyCases=false;                    // share_story_cases: split the cases of a story order already under way
    std::string storyTake="keep";              // story_take_cases: keep | share
    std::string storyFinish="each";             // story_finish: each | together
    std::string storyLast="delivered";        // story_last_case: delivered (wait for the holder) | always
    std::string storyDelivered="remove";      // story_delivered_cargo: remove | keep
    std::string cutsceneSkip="each";          // cutscene_skip: each | majority | all | host
    unsigned cutsceneVote=60;                 // cutscene_vote_seconds, 10..120
    bool spectate=false,storyBosses=false,hostFights=false,joinFights=false,enemyPositions=false;
    unsigned bodyDetail=30,bodyHide=0;        // body_detail_metres, body_hide_metres (0: never); the mod's defaults
};
inline constexpr unsigned BodyMetresMax=10000,CutsceneVoteMin=10,CutsceneVoteMax=120;
// launcher.ini [launcher]: a value that is missing or not valid is the default.
GroupChoices groupChoicesFromIni(const std::string& ini);
std::vector<std::pair<std::string,std::string>> groupChoicesPairs(const GroupChoices&);
// The config keys of the choices for a group session ("" outside group play).
std::string groupChoicesConfig(const Session&);
}
