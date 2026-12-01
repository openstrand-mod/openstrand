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
    std::string storyFinish="each";             // story_finish: each | together | host
    std::string storyLast="delivered";        // story_last_case: delivered (wait for the holder) | always
    std::string storyDelivered="remove";      // story_delivered_cargo: remove | keep
    std::string storyEarly="allow";           // story_early_finish: allow | ask | all
    std::string cutsceneSkip="each";          // cutscene_skip: each | majority | all | host
    unsigned cutsceneVote=60;                 // cutscene_vote_seconds, 10..120
    bool spectate=false,storyBosses=false,hostFights=false,joinFights=false,enemyPositions=false;
    unsigned bodyDetail=30,bodyHide=0;        // body_detail_metres, body_hide_metres (0: never); the mod's defaults
    // The built group-play features that had no control (extras() below lists each with its launcher.ini key), all off.
    bool groupMarkers=false,riderPose=false,vehiclePush=false,othersDeathPose=false,gestures=false,groupLoad=false,
         parkedVehicles=false,groupVoidouts=false,groupReplays=false,groupBossReplays=false,groupFootpaths=false,groupWear=false,
         groupZiplines=false,groupBoard=false,groupPullFree=false,groupScan=false,groupRoster=false,groupCarry=false,fightHandoff=false;
    // Key choices (virtual-key codes): route_record_key (K by default, never off here: the group's race start needs it),
    // job_board_key and hostile_key (0: off, the mod's default).
    unsigned routeKey=0x4b,jobBoardKey=0,hostileKey=0;
    unsigned cutsceneWindow=120;              // cutscene_window_seconds, 10..600: players who enter a cutscene this close together vote together
};
// One of the features above: its launcher.ini key (also its key in the mod's configuration) and its field.
struct Extra {const char* key;bool GroupChoices::*field;};
const std::vector<Extra>& extras();
// The keys a player may choose for the three key choices: letters, a few function keys and the editing keys. Never a
// mouse button, a modifier or Esc, which the mod does not read as a key press.
struct KeyOption {unsigned vk;const char* name;const char* label;};
const std::vector<KeyOption>& keyOptions();
unsigned parseKey(const std::string& name,unsigned fallback);   // by name ("K", "F8"); "off" is 0; anything else: fallback
std::string keyName(unsigned vk);                                // the name parseKey takes ("off" for 0)
// What the mod or the game already uses the key for, in words ("" nothing), so the picker can warn. `own` is the
// choice's own default, which is not a conflict.
std::string keyUse(unsigned vk,unsigned own);
// The route key is written only when the mod would accept it beside its other keys: not F2 (the bug mark), J (riding
// along), F9 (the catch-up key) and, when cargo hand-over is on, H.
bool routeKeyUsable(unsigned vk,bool handover);
inline constexpr unsigned BodyMetresMax=10000,CutsceneVoteMin=10,CutsceneVoteMax=120,CutsceneWindowMin=10,CutsceneWindowMax=600;
// launcher.ini [launcher]: a value that is missing or not valid is the default.
GroupChoices groupChoicesFromIni(const std::string& ini);
std::vector<std::pair<std::string,std::string>> groupChoicesPairs(const GroupChoices&);
// The config keys of the choices for a group session ("" outside group play).
std::string groupChoicesConfig(const Session&);
// The chosen route key as a config key (",\"route_record_key\":75"), "" for the default or a key the mod would refuse.
std::string routeKeyConfig(const Session&);
// job_board_key and hostile_key, written only when the config built so far (`soFar`) has what they need: the job board key
// needs jobs, the hostile key needs hostile mode.
std::string keyChoicesConfig(const Session&,const std::string& soFar);
}
