#pragma once
#include "../mod/comfort.h"
#include <string>
#include <utility>
#include <vector>

namespace launcher {
struct Session;
// Cargo hand-over (group_handover and its key): on in every group session that has the server's notice token and other players
// drawn. The case ledger's give runs in it, so it is not a choice. The other group features are the choices below.
std::string groupFeaturesConfig(const Session&);

// The player's choices on the Group settings page (docs/reference/launcher-options.md). They apply to group play only;
// each is on, or at the mod's own default, until the player changes it; only the modes in development and the unfinished are off. A choice that needs a part of group play the
// session does not have (other players drawn, the server's notice token) is left out of the config, never refused.
struct GroupChoices {
    std::string storyFinish="each";             // story_finish: each | together (host is hidden until ready; the launcher never offers or reads it)
    std::string storyEarly="allow";           // story_early_finish: allow | ask | all
    std::string storyLead="each";             // story_lead: each | one (nobody is refused, or one player leads each story order: the order gate)
    std::string cutsceneSkip="each";          // cutscene_skip: each | majority | all | host
    // cutscene_watch: how a friend's cutscene is watched together (mod/cutwatch.h): auto (near in a shared story, off in each one's own) | off | near | anywhere;
    // cutscene_watch_metres is the distance of near (0: no limit), cutscene_short_seconds the length under which nobody is moved (0: any length); both ini-only
    std::string cutsceneWatch="auto";unsigned cutsceneWatchMetres=120,cutsceneShortSeconds=15;
    unsigned cutsceneVote=60;                 // cutscene_vote_seconds, 10..120
    bool spectate=true,storyBosses=true;
    bool fights=true;                         // group_fights: Fights together, one box; it writes both mod keys, host_fights and join_fights, with one value
    bool enemyAuthority=true;                 // group_enemy_authority: on unless the player turned it off
    bool storyDialogs=true;                   // story_dialogs: questions to the group as dialogs of the game's own; on unless the player turned it off (launcher.ini only)
    unsigned bodyDetail=30,bodyHide=0;        // body_detail_metres, body_hide_metres (0: never); the mod's defaults
    // The group-play features with a box of their own (extras() below lists each with its launcher.ini key and its default).
    bool groupMarkers=true,riderPose=true,vehiclePush=true,gestures=true,groupLoad=true,
         parkedVehicles=true,groupVoidouts=true,groupFootpaths=true,
         groupReplays=false,  // group_replays: Boss Battle replays together; with the story bosses also group_boss_replays (one shared boss)
        groupWear=true,
         groupZiplines=true,groupBoard=true,groupPullFree=true,groupScan=false,groupRoster=true,groupCarry=true,
         groupSignals=true,groupShout=true,groupRescue=true,lostCargoNotices=true,groupMaterials=true,groupSigns=true,storyPanel=true,
         skipBtCamera=false,hideTips=false,skipResults=false,skipLoadingWait=false,skipKnownScenes=false,skipAllScenes=false,fewCargoLabels=false,noCargoLabels=false,   // "I have played this before" (the mod's skip_bt_camera, hide_tips, skip_results, skip_loading_wait, skip_scenes, cargo_labels): the player's own, in every mode and alone, no style touches them
         keepOwnLook=true,    // keep_own_look: the player's own look is put back after a start from another player's save; on in every mode, written only when turned off
         storyCatchUp=true,storyOffer=true,   // the group's story save (groupflow.h): asked when the group is further on; own saves offered to it. The launcher's own, never in the mod's config
         statusScreen=true,   // status_screen: the mod status screen (F5), on in every mode; written only when turned off (the mod defaults to on)
         groupMenu=true,      // group_menu: the menu for the cargo and what happened while the player was away (the group panel's key); written only when turned off
         groupMenuNews=true,  // group_menu_news: the card with it after a start; written only when turned off
         replaceRuinedCargo=true,  // replace_ruined_cargo: a ruined package of a main order does not end it, a terminal gives a new one; written only when turned off
         peopleOnWay=true,    // people_on_way: people walk the roads of a server, on the ways players went on foot, the own among them; written only when turned off
         overlay=true,        // overlay: what the mod draws over the game (title card, scoreboard, finder, building from the air); written only when turned off
         caseMarkers=true;   // case_markers: the shared story orders' cases on the HUD and the map (needs the case ledger)
    // Key choices (virtual-key codes): route_record_key (K by default, never off here: the group's race start needs it),
    // job_board_key and hostile_key (0: off, the mod's default), handover_key (H by default, never off: the mod needs a key)
    // and strandbox_key (F6 by default; 0: Strandbox only from the F7 menu).
    unsigned routeKey=0x4b,jobBoardKey=0,hostileKey=0,handoverKey=0x48,strandboxKey=0x75;
    unsigned cutsceneWindow=120;              // cutscene_window_seconds, 10..600: players who enter a cutscene this close together vote together
    // My character: the character the others see this player as (docs/design/character-choice.md 3.9). The key of the character table
    // (common/characters.h) as saved; an unknown, not offered or not allowed key is sent as Sam (resolveCharacter). Personal: never set
    // by the host's play style. show_characters: see the others as the characters they chose; off draws everybody as Sam.
    // self_character: see yourself as your own character too (the self view); off keeps your own Sam.
    std::string myCharacter="sam";bool showCharacters=true,selfCharacter=true;
    // Joiner cargo (docs/design/joiner-cargo.md): the player's standing answer to the server's question about the host's cargo in their game
    // when the server's rule is `ask`: ask (the question is shown in the game), host (keep the copy), order (story cargo and gear only) or
    // merge (put aside what the host already carries). Personal; written to the mod only when it is not ask.
    std::string joinerCargo="ask";
    // story_take_gear: what becomes of the player's own gear and lockers when another player's save takes the place of theirs (ownthings.h):
    // own (theirs stays, the other player's is put aside), both, or save (they play with what that save has; their own waits). The launcher's own.
    std::string takeGear="own";
    // suit_color: the colour of Sam's suit: "game" (as in the save) or "0".."16" (mod/suitcolor.h).
    std::string suitColor="game";
};
// One of the features above: its launcher.ini key (also its key in the mod's configuration), its field and whether it is on
// until the player turns it off.
struct Extra {const char* key;bool GroupChoices::*field;bool on;};
const std::vector<Extra>& extras();
// The keys a player may choose for the five key choices: letters, a few function keys and the editing keys. Never a
// mouse button, a modifier or Esc, which the mod does not read as a key press.
struct KeyOption {unsigned vk;const char* name;const char* label;};
const std::vector<KeyOption>& keyOptions();
unsigned parseKey(const std::string& name,unsigned fallback);   // by name ("K", "F8"); "off" is 0; anything else: fallback
std::string keyName(unsigned vk);                                // the name parseKey takes ("off" for 0)
// What the mod or the game already uses the key for, in words ("" nothing), so the picker can warn. `own` is the
// choice's own default, which is not a conflict.
std::string keyUse(unsigned vk,unsigned own);
// The route key is written only when the mod would accept it beside its other keys: not F2 (the bug mark), J (riding
// along), F9 (gives put-aside cargo back) and, when cargo hand-over is on, its key (`handoverKey`; 0: hand-over is off).
bool routeKeyUsable(unsigned vk,unsigned handoverKey);
// The hand-over key is written only when the mod would accept it: not J (riding along), F9 (gives put-aside cargo back), a key the
// mod or the game reserves (the mod's own refusal list), the key of test mode's material crates while test mode is on, and
// not the route key the mod will get (`routeKey`).
bool handoverKeyUsable(unsigned vk,unsigned routeKey,bool testMode);
// The keys the mod will get for a group session after those checks: hand-over is judged by its own rules, the route key
// by the hand-over key, and a hand-over key equal to the route key goes back to H. `handover` is 0 when hand-over is off.
struct SessionKeys {unsigned route=0x4b,handover=0;};
SessionKeys sessionKeys(const Session&);
SessionKeys resolveKeys(const GroupChoices&,bool handoverOn,bool testMode);
// The note under the key pickers (""): a key the mod will not take (the game then keeps the key's default), two choices on one
// key, and a key the mod or the game already uses (both would react). Judged as if cargo hand-over were on.
std::string keyNote(const GroupChoices&);
inline constexpr unsigned BodyMetresMax=10000,CutsceneVoteMin=10,CutsceneVoteMax=120,CutsceneWindowMin=10,CutsceneWindowMax=600;
// launcher.ini [launcher]: a value that is missing or not valid is the default. The old umbrella key new_group_features is ignored
// (the features it held are on by default) and never written again.
GroupChoices groupChoicesFromIni(const std::string& ini);
std::vector<std::pair<std::string,std::string>> groupChoicesPairs(const GroupChoices&);
// The config keys of the choices for a group session ("" outside group play).
std::string groupChoicesConfig(const Session&);
// "status_screen":false when the player turned the mod status screen off, "overlay":false for the drawing over the game and "people_on_way":false for the people on the roads, in any session (the mod's default is on); else nothing.
bool onUnlessOff(const std::string& key);   // a switch the mod has on in every mode unless it is written false
std::string statusScreenConfig(const Session&);
// The player's own look (the mod's keep_own_look): "keep_own_look":false when the player turned it off; else "look_player" (the Steam account,
// when known) and "look_from_other":true when this start loads another player's save (the mod puts the player's look back); else nothing.
std::string ownLookConfig(const Session&);
// What a player who knows the game goes through by itself; in every mode and alone. Written only when chosen.
bool veteran(const std::string& key);
bool launcherOnly(const std::string& key);   // a switch the launcher acts on by itself: no style touches it and the game is not told
mod::comfort::Settings comfortOf(const GroupChoices&);   // the same switches for the normal game (docs/design/comfort-mode.md)
std::string veteranConfig(const Session&);
// "joiner_origin":"host-save" and "joiner_generation" when this start loads the host's save as taken (Session::hostGeneration); else nothing.
std::string joinerConfig(const Session&);
// What a saved character pick comes to for a server: `key` is what is written (Sam: nothing is), `note` says why a pick was not kept
// ("" when it was). `serverRule` is the server's rule `characters` as its answer gave it ("" is all).
struct CharacterPick {std::string key="sam";std::string note;};
CharacterPick resolveCharacter(const std::string& saved,const std::string& serverRule);
// The list the launcher shows: every character of the table in the order the drop-down has them (Sam first, the recommended ones, then
// all the rest sorted by label), each with whether it can be chosen now and, when it cannot, the reason.
struct CharacterEntry {std::string key,label;bool recommended=false,usable=true;std::string why;};
std::vector<CharacterEntry> characterEntries(const std::string& serverRule);
// "my_character", "characters", "show_characters" and "self_character" for a group session ("" outside group play): my_character only
// for a pick that is not Sam and is offered and allowed; characters (the server's rule, as the server canonicalised it) only when it
// is not all; show_characters and self_character only when the player turned them off.
std::string characterConfig(const Session&);
// The chosen route key as a config key (",\"route_record_key\":75"), "" for the default or a key the mod would refuse.
std::string routeKeyConfig(const Session&);
// job_board_key and hostile_key, written only when the config built so far (`soFar`) has what they need: the job board key
// needs jobs, the hostile key needs hostile mode.
// The rule open_play (Session::openPlay): jobs, the job finder on F11, and the Strandbox where everyone may publish; only the keys not written
// yet. Hostile matches can be chosen there: shoves only, on U unless the player set a key of their own.
constexpr unsigned PlayKey=0x7a,OpenShoveKey=0x55;
std::string openPlayConfig(const Session&,const std::string& soFar);
std::string keyChoicesConfig(const Session&,const std::string& soFar);
// The chosen Strandbox key as a config key (",\"strandbox_key\":117"; 0 is F7 only); the caller writes it beside strandbox.
std::string strandboxKeyConfig(const Session&);
}
