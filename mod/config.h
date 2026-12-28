#pragma once
#include "discovery_options.h"
#include <optional>
#include <string>
#include <vector>
#include <cstdint>
namespace mod {
constexpr unsigned OthersMax=32;   // others.h MaxOthers
constexpr unsigned OthersCarryMax=32;      // others_carry (others.h MaxCarriers)
constexpr unsigned BodyMetresMax=10000;   // bodylod.h MetresMax
// Test mode for alpha testers (testmode.h, README "Test mode"): the config's one nested object,
// "test_mode":{"materials":85,"stamina":true,"blood":true,"battery":true}. Absent: off. Present (even {}): on, every
// switch at its default. materials: the virtual-key code of the key that drops a set of material crates (0: none).
constexpr unsigned TestMaterialsKey=0x55;   // U: free in the game's default bindings and not one of the mod's keys
constexpr unsigned StrandboxKey=0x75;       // F6: Strandbox's own key; not in the recorded default bindings (F8 is), not one of the mod's keys
struct TestMode { bool on=false;unsigned materialsKey=0;bool stamina=false,blood=false,battery=false; };
// Keys test mode may not take: the mod's own (F1 guide, F2 bug mark, F3 switches, F7 debug menu, P server page, X quick chat, Y chat, Tab, B ping, L like, N blood) and the mouse buttons,
// Escape, Enter and modifiers; the passenger key is checked against the config's own values.
bool testKeyRefused(unsigned vk);
struct Config {
    std::vector<std::string> retiredKeys;   // keys of retired features this config still has: ignored, named in the mod log
    bool playerColours=false;
    unsigned slot=0;
    std::string nickname, provider;
    uint64_t session=0;
    // Other players are met through the players' own server (`server`, `relay`, `others`); a config without a server
    // plays alone (the launcher's Play solo).
    bool travel=false; // Opt-in travel through the server page; requires a notice token and group play.
    bool spectate=false; // Opt-in watching another player's delivery (spectate.h); requires group play, others, relay, game_thread and puppet_probe.
    // The players' own server when it is not on this PC: a numeric IPv4 address that `relay` and
    // `online_server` may then name. The proxy's network policy must list it too (COOP_NETWORK_PEERS). 0 = none.
    std::string server;uint32_t serverAddress=0;
    bool logging=true, required=false, discovery=false, selfTick=false, gameThread=false, puppetProbe=false, virtualPad=false, autoContinue=false;
    std::string relay,relayKey;uint32_t relayAddress=0;uint16_t relayPort=0;uint64_t playerId=0;   // the relay for other players (core/relay.h); empty = none
    // Broadcast: who this player sees of the players near, "everyone" (at most the server's cap), "friends" (his friend
    // list on the server) or "nobody". Sent in every HELLO; the server's record of his choice comes first.
    std::string showOthers="everyone";
    unsigned others=0;         // the most other players shown, presence only (others.h); 0: off
    // Fights with visitors (fights.h; broadcast only; not run live): a catcher fight in this game is offered to the
    // players near (host_fights), and this game joins one it is offered as a visitor (join_fights).
    bool hostFights=false,joinFights=false,fightHandoff=false;
    // Story bosses fought together (storyboss.h; broadcast only, group play): players near each other in the same story
    // boss fight (BossBattle, kinds 110..114) share one authoritative health bar with nearest-player ownership and hand-off.
    bool groupBosses=false;
    // Test and spawn on demand (group_boss_replays, with group_bosses): a private-room Boss Battle replay (fact 12) is
    // shared as a story boss too, so a BT boss can be fought together without a save at that point of the story.
    bool groupBossReplays=false;
    bool groupBossMirror=true,groupBossHits=true,groupBossFinish=true,groupBossScale=true,groupBossHitsLethal=false;   // the shared story boss copy (storyboss.h)
    bool groupBossHiggs=false,groupBossCliff=false; // UNVERIFIED human health readers; off until checked live
    uint64_t groupBossHiggsUnitRva=0x3e2b878,groupBossCliffUnitRva=0x3e2a8b0; // exact actor-unit vtable RVAs (both measured live)
    // What other players are shown with besides body, pose and name (others.h). Shown only: nothing of the world.
    bool othersHeld=false;     // others_held (with others_gear): what other players hold in their hands, as film props on their bodies (held.h)
    bool othersHeldApply=false; // others_held_apply (with others_held): the native calls that make and hang those props; off until proven live
    bool othersGearLooks=false;      // others_gearlooks (with others_gear): other players' gear variations and shader variables, and the BB's pod light (gearlook.h)
    bool othersGearLooksApply=false; // others_gearlooks_apply (with others_gearlooks): the native calls that change a copy's variations and variables; off until proven live
    bool othersLooks=false;    // others_looks (with others_gear): other players' suit colour, exos variation, cap and glasses on their bodies (looks.h); native calls not run live
    bool othersGear=false;     // the gear each other player wears, copied onto that player's body (gear.h, Mirrors); not run live
    unsigned othersCarry=0;    // with others_gear: the carried cases of the nearest N other players (cargo_stack.h, Stacks); 0: off; not run live
    // Lab only (refused in a release build), with others_gear: where a weapon a player's set names hangs on that
    // player's body (gear.h, planFor): "" off, a helper name (HLP_...), or "holster" (where this porter's own hangs).
    // Config "hand" is HLP_R_Hand. Only coop-swarm's stand-ins send one; a copied weapon entity has no weapon slot.
    std::string othersWeapon;
    bool partnerTag=false;     // partner_tag: each other player's name over his body (nametag.h); the key keeps its old name
    unsigned partnerShoutVoice=0; // partner_shout_voice: which of a body's sentence containers a group shout plays (0..15)
    bool helpPage=false;       // hold F1: the co-op keys (help.h): a card, or the game's common telop where the overlay cannot draw
    bool debugMenu=false;      // debug_menu: F7 opens the debug menu (debugmenu.h, docs/debug-menu.md); test mode opens it too
    std::string serverWorld;   // this server's id: only its structures stand in the world (serverworld.h); "": the save's stay
    bool powers=false;         // leaps, and vehicles that change, for everyone outside a run (docs/design/wild.md); the server's rule
    bool freeBuild=false;      // every rule on where a structure may stand is off (freebuild.h); the server's rule
    bool playerHud=false;      // other players beyond the bodies drawn here as HUD markers (hudmarkers.h); needs player_map
    bool playerMap=false;      // the other players on the game's map (mapicons.h); needs online_server and strand_token
    bool groupMarkers=false;   // group_markers: this player's map pins said to the server, the others' drawn on his map (groupmarkers.h); online_server and strand_token
    bool chat=false;           // Y: text chat through the server (chat.h); needs online_server and strand_token
    bool playerStats=false;    // player_stats: P shows the server's leaderboards; presence to the relay while alone (playerstats.h)
    bool quickChat=false;      // X (hold): quick-chat wheel of fixed lines (quickchat.h); needs chat
    bool serverInfo=false;     // P: the server, who is on it and its rules: the group menu's Players page, without the menu the game's common dialogue (serverinfo.h)
    std::string ownKeys;             // own_keys: which of the mod's keys are somewhere else, "ping=G,like=B" (common/ownkeys.h); every other key here is its usual one
    unsigned passengerKey=0x4a;      // with others_vehicles: next to another player's truck this key gets on and off (passenger.h); 0: off
    bool partnerAnimation=true;      // partner_animation: the other players' own animation controls on their bodies (controls.h)
    bool partnerSkeleton=true;       // partner_skeleton: each player's whole final skeleton pose in their animation sample, written over their body's joints (skeleton.h); needs partner_animation
    unsigned animposeSlots=128;      // animpose_slots: bodies the animate hook can pose at once (1..512); more keep their controls
    bool skeletonLog=false;          // lab skeleton_log: this porter's and every body's joint rotations in the log every 200 ms (kit skeleton comparison)
    bool recordAnimation=false;      // lab: every animation sample sent also goes into the presence log (coop-swarm --replay --with-animation)
    bool partnerPoses=true;          // partner_poses: a downed or caught player in the game's own collapse and BT-drag poses (double.h DeadPoseBit); false: laid flat
    bool bodyRepGuard=true;          // the mod's bodies never run the inventory display for this porter's cargo (repguard.h); false only to compare
    bool routeGuard=true;            // route_guard: a broken order route in the save is mended before the game reads through it (routeguard.h); false only to compare
    bool answerGuard=true;           // an online answer the game would crash on is ignored instead (answerguard.h); false only to compare
    unsigned bodyDetailMetres=30;    // the other players' bodies beyond this many metres cast no shadow and run no cloth simulation (bodylod.h); 0: never
    // Character choice (docs/design/character-choice.md section 3.9): the character others see for this player, whether other
    // players are drawn as theirs, the server's allowed list, and the numbers of the bodies. 0 means no limit where said.
    std::string myCharacter="sam";            // my_character: the table's key (common/characters.h); an unknown, not offered or not allowed key is sent as Sam
    bool showCharacters=true;                 // show_characters: see other players as the characters they chose
    int suitColor=-1;                         // suit_color: "game" (-1: as the save has it) or 0..16, the colour of Sam's suit (suitcolor.h)
    bool selfCharacter=true;                  // self_character: see yourself as your own character (stage 9, the self view)
    std::string characters="all";             // characters: the server's rule as the launcher writes it (all, recommended, sam or a list of keys; parsed by characters::parseRule)
    unsigned characterBodies=8,characterKinds=4;   // character_bodies, character_kinds: players drawn as characters at once / different characters loaded at once (0: no limit)
    unsigned characterMetres=80;              // character_metres: beyond this a character player is drawn as Sam (0: no limit)
    unsigned characterHoldS=10,characterStableMs=1000;   // character_hold_s, character_stable_ms
    unsigned characterLoadMs=20000,characterRetries=5;   // character_load_ms, character_retries (0: never retry)
    std::vector<unsigned> characterRetryS={60,120,300};  // character_retry_s: the waits between tries, seconds
    unsigned characterPoseWaitMs=3000,characterForceMs=100,characterLatchFrames=10,characterHideS=30;   // character_pose_wait_ms, character_force_ms (0: never forced), character_latch_frames, character_hide_s
    std::string skeletonBackend="auto";       // skeleton_backend: auto, handlers or animate (how a body's joints are written)
    bool characterGear=true,characterLooks=true;   // character_gear, character_looks: gear (stage 7) and looks (stage 8: suit colour, exos, hood, head cover, exo carrier, tag height) on character bodies
    unsigned bodyHideMetres=0;       // the other players' bodies beyond this many metres are hidden and shown as far players on the HUD (bodylod.h); 0: never
    // mule_actor_pool: the MULE manager's actor pool (mulepool.h), set at start-up; 0: the default (512 with puppet_probe
    // or the Strandbox, else the game's 256); clamped to what the game's object registry holds (mulepool::Max).
    unsigned muleActorPool=0;
    bool spawnPreload=true;unsigned spawnPool=32,spawnBossPool=16;   // spawn_preload, spawn_pool, spawn_boss_pool (config.cpp)
    std::string onlineServer;  // a private server's sign-in address for the game's online layer (online.h); empty = none
    // game_service: co-op with the game's own online service (docs/design/online-coop.md). The game signs in to it with this player's own account and is
    // left alone with it; online_server is then only the mod's own way to the group's server. What would reach other people's worlds through that service, or
    // asks the game's online layer more often than the game does, is off whatever else the config says: serviceOff names what this start lost by it.
    bool gameService=false;std::vector<std::string> serviceOff;
    std::string serviceStandIn;   // game_service_stand_in (lab only, refused in a release build): a sign-in address on this PC in the service's place
    // What the game is told (strand_notices.h): with online_server, a line in the game's info log when something this
    // player built is not shared on that server (held, kept, waiting) and when it becomes shared. The mod reads his
    // own objects' states with `strand_token`, a notice token the launcher took for him (world/README.md).
    bool strandNotices=false;std::string strandToken;
    // Lost cargo (lostcargo.h): with online_server and strand_token, a line in the game's info log when another player
    // delivered this player's lost cargo on that server. The sharing itself is the game's and the server's.
    bool lostCargoNotices=false;
    // With online_server: structures other players built, as the game makes them from that server's answer, are built
    // at once instead of held by the game's range test or taken down by its placement check (received.h). Not run live.
    bool buildReceived=false;
    // group_signs: with online_server and strand_token, the signs other players put up on that server stand here
    // within seconds (`…/coop/signs`), with their kind, comment and likes, and go when taken down (groupsigns.h).
    bool groupSigns=false;
    bool caseLedger=false;       // case_ledger: cargo and story cargo through the server's case ledger (caseledger.h); on by default in group play, "case_ledger":false is the kill switch: cargo and story cargo are not shared then (each game keeps its own)
    bool caseMarkers=false;      // case_markers: the cases of this game's shared story orders on the HUD and as pins on the map (casemarkers.h); on with case_ledger, needs it; player_hud and player_map each gate their half
    bool parkedVehicles=false;   // parked_vehicles: vehicles left for the others through the server, real and drivable there (parked.h)
    bool othersVehicles=false;
    // rider_pose: a porter riding along (J) gets the game's own riding pose (Is_Vehicle and Vehicle_Type on his own
    // animation records) and sits in the truck's cab instead of hanging on its side (passenger.h Pose, CabSeat).
    // Needs others_vehicles and the passenger key. Not run live.
    bool riderPose=false;
    // vehicle_push: driving into another player's vehicle (it has no collision) moves this porter's own vehicle out of
    // its box with the game's entity placement (othervehicles.h push). Needs others_vehicles. Not run live.
    bool vehiclePush=false;
    // others_collision: other players' bodies near this porter stop him like any other character (collide.h: a capsule of the
    // game's own kind on the nearest bodies). Needs others and puppet_probe. Native calls not run live.
    bool othersCollision=false;
    // ride_camera: a porter riding along (J) gets the driver's ride camera on the vehicle he rides, and that vehicle does not
    // block it (ridecam.h). Needs others_vehicles and the passenger key. Native writes not run live.
    bool rideCamera=false;
    // save_guard: a save the game makes while this porter rides along ends the ride first (he is put down beside the
    // vehicle) so no save records him at the seat, and he cannot get on while one is under way (saveguard.h). Needs
    // others_vehicles and the passenger key. Native hook not run live.
    bool saveGuard=false;
    // vehicle_drive: another player's vehicle driven here as a real vehicle by the game's NPC drive controller (real wheels and
    // physics, drivefollow.h) instead of the display copy that is moved. On by default, but inert (a dry run that only counts
    // what a follower would do) until vehicle_drive_apply, off until a live run proves the game calls, which also needs
    // others_vehicles and parked_vehicles. Not run live. The owner says his inputs on the wire (DRIVE, drivewire.h) while vehicle_drive is on.
    bool vehicleDrive=true,vehicleDriveApply=false;
    bool othersCarts=false;
    bool othersSound=true,othersVoice=true;   // others_sound, others_voice: other players' footsteps, gear and voice lines are heard from their drawn bodies (soundsync.h)
    bool othersSoundApply=false,othersVoiceApply=false;   // the native detours and calls behind them, off until a live run proves them: off, the module only counts what it heard
    bool othersDeathPose=false;  // others_death_pose: collapse -> lying -> disappear/respawn lifecycle for downed players in group play (death_pose.h)
    bool groupEnemies=false;
    bool groupBtHunts=false;        // group_bt_hunts: the hands and the tar of another player's BT hunt are there in this game too (hunts.h)
    bool groupGazerAuthority=false; // group_gazer_authority: the same for the world's gazers (btworld.h), with group_enemy_authority
    bool groupEnemyAuthority=false; // group_enemy_authority: the world's camp MULEs and Demens react to every Sam, each member run by the game of the Sam it engages (worldmules.h)
    bool enemySeparate=false;   // enemy_separate: a followed MULE copy is put 0.6 m off the local Sam's body (enemysep.h); off until a live measurement says it is needed (the ENEMYSEP log line)
    bool groupEnemyPuppets=true,groupEnemyCampGate=true,groupEnemyRestrain=false;   // group_enemy_puppets: another game's MULEs frozen and driven (enemypuppet.h); group_enemy_camp_gate: a camp changes hands as a whole (authority_camp.h); group_enemy_restrain: a relayed restrain fills the tie gauge (enemyrelay_rules.h; off: the gauge offsets are not live-proven). All need group_enemy_authority
    // group_enemy_native_damage: a relayed MULE hit the record queue does not cover is applied through the game's own DamageInfo ->
    // OnHit path (enemyhit_apply.h). Off: the record queue and the pools apply it as before. Off by default: the path is native and
    // not yet verified in a live game. Needs group_enemy_authority and game_thread.
    bool groupEnemyNativeDamage=false;
    bool groupGazerHealth=true;             // group_gazer_health: a gazer another player hurt loses the same share of life here (bts.h GazerHp); needs group_enemies
    bool groupCleared=true;                 // group_cleared: a cleared area (catcher fight won) is written into every other game of the shared story (groupcleared.h); acts with group_enemies and story_shared
    bool groupEnemyVitals=true;             // group_enemy_vitals: a followed MULE's life and stamina are its authority's (enemyhit.h follow); acts on members under the authority scheme (job traps with sync=authority, the camps with group_enemy_authority)
    bool groupEnemyPerceive=true;           // group_enemy_perceive: enemies perceive every Sam's body (perceive.h); inert without group_enemy_authority
    bool groupEnemyPerceiveApply=false;     // group_enemy_perceive_apply: the stimuli for other players' bodies and the removal guard are written to the game (perceive_stim.h); off until proven live
    bool groupEnemyPerceivePickApply=false; // group_enemy_perceive_pick_apply: the sensor result's first record is the picked player's (perceive_hook.h), with the key above
    bool groupCorpses=true,groupCorpseApply=false;   // group_corpses: a dead MULE's corpse lying, carried or gone shared (corpse.h); group_corpse_apply: the native hide of the copy
    bool groupBaggageGate=true,groupBaggageGateApply=false;   // group_baggage_gate: no cargo moves into a MULE or MULE post held for another game (baggagegate.h); _apply: the detour on the game's check
    bool groupVoidouts=false;    // group_voidouts: opt-in craters through the server, independently of group_enemies
    bool groupReplays=false;     // group_replays: Boss Battle replays started together and one boss life (groupreplay.h); with group_enemies
    bool groupPings=false;       // group_pings: B pings where this porter stands, L likes the nearest other player (grouppings.h)
    // group_signals: the players near who are down, caught by BTs or calling out told in the info log by name, and their
    // blood and stamina on their name tags (groupsignals.h); group_shout (with it): a voice line from a caller's body.
    bool groupSignals=false,groupShout=false;
    // group_handover: H hands the cargo this porter holds to the nearest other player, and takes what one offers him,
    // the server deciding each step (handover.h); handover_key: that key (a virtual-key code, H by default).
    bool groupHandover=false,handoverPrompt=false;unsigned handoverKey=0x48;
    // group_load: that key next to another player's truck, bike or floating carrier loads the cargo onto it, in its owner's
    // game (vehicleload.h); with group_handover and others_vehicles or others_carts.
    bool groupLoad=false;
    bool groupPullFree=false;    // group_pull_free: N assists an active BT struggle before giving blood
    bool achievementGuard=true;  // achievement_guard (on by default): the game's Steam achievements and stats reach Steam in ordinary play and are held back while a test tool is in use and for the session after a spawn, a lab command or god mode (achievements.h)
    bool labGodmode=false;       // lab_godmode (lab, needs puppet_probe): godmode.h on in every settled world
    bool labMissionStartProbe=false;   // lab_mission_start_probe: read-only detours on the mission start transition, MSTART lines (missionstart.h)
    bool groupRescue=false;      // group_rescue: N gives a downed or caught player within 3 m blood from this porter's (rescue.h)
    bool groupFootpaths=false;   // group_footpaths: the game asks again for other players' walked paths when the server has new ones (groupfootpaths.h)
    bool buildSocial=false;      // build_social: received structures show their builder's name and the server's likes, the game's like history read every 3 s (structure_social.h); with build_received
    bool groupZiplines=false;    // group_ziplines: zipline links checked and repaired, own zipline levels said (ziplines.h)
    bool gestures=false;         // gestures: NumPad 1-5 play one of the game's in-game gestures on this porter (gestures.h)
    bool groupScan=false;        // group_scan: this porter's Odradek scans sent to the players near, theirs told and shown (groupscan.h)
    bool groupTogether=false;    // group_together: deliveries made with players near credited through the server (together.h)
    bool groupRoster=false;      // group_roster: O, the player list: the group menu's Players page; without the menu held, [ and ] watch (roster.h)
    bool storyPanel=false;       // story_panel: the story strip, hand-in and vote cards, and the group panel (storypanel.h)
    unsigned storyPanelKey=0x73; // story_panel_key: opens the group menu (F4 by default); without the menu, holds the group panel
    bool groupMenu=true,groupMenuNews=true;unsigned groupMenuKey=0;   // group_menu, group_menu_news, group_menu_key: the group's menu (groupmenu.h), the card after a start, its key (0: a short press of story_panel_key)
    bool replaceRuinedCargo=true;   // replace_ruined_cargo: a ruined package of a main order does not end the order, a terminal gives a new one (ruinedcargo.h)
    bool keepOwnLook=true;       // keep_own_look: the player's own look is remembered and put back after a start from another player's save (ownlook.h); on in every mode
    uint32_t lookPlayer=0;       // look_player: the Steam account the launcher says is playing (the look file's name); 0: not known
    bool lookFromOther=false;    // look_from_other: this start loads another player's save (the host's, as taken)
    std::string joinerOrigin,joinerGeneration;   // joiner_origin, joiner_generation: this start loads the host's save as taken, and which host save (the hello carries both; joiner cargo, docs/design/joiner-cargo.md); empty: the save is the player's own
    unsigned joinerRestoreKey=0;                 // joiner_restore_key: a press gives back what the server put aside at the join (F9 by default with case_ledger; 0: no key)
    std::string joinerCargo="ask";               // joiner_cargo: the player's standing answer when the server asks what to do with the host's cargo in their game: ask, host, order or merge
    bool jobTour=true;            // job_tour: before a server's job is played for the first time the camera flies along it (tour.h)
    bool jobLinks=false;          // job_links: on the main server; a published job's web link is put on the clipboard
    std::string language;         // language: of what the overlay says (common/tongue.h), "" the one of Windows, "en" English
    std::string playAs;           // play_as: what he came for (finder.h Came): matches, deliver, people or build; "" matches
    std::string jobOpen;          // job_open: the job a link named; the finder opens on it
    bool jobFinder=false;unsigned playKey=0x7a;   // job_finder, play_key (F11): something to play, from the server's jobs (finder.h)
    bool peopleOnWay=true;       // people_on_way: people walk the paths others walked (passers.h), and his own way on foot is sent to the server for it; false: neither
    bool overlay=true;           // overlay: what is drawn over the game's picture (overlay.h): the title screen's card, the match scoreboard, the editor's screens; false: the game's own captions only
    bool statusScreen=true;      // status_screen: the mod status screen (modstatus.h; on in every mode): what runs, what each feature changes, what is not working and why
    unsigned statusKey=0x74;     // status_key: opens it and turns its pages (F5 by default; 0: no key, the one-time notice still shows)
    bool storyCardTerminal=true,storyCardCutscene=true;   // story_card_terminal, story_card_cutscene: the hand-in card at the terminal and the vote card in a cutscene (storycards.h); both need story_panel
    bool groupBoard=false;       // group_board: read-only delivery summaries on the server/player page (board.h)
    bool groupCarry=false;       // group_carry: H carries a player near who is down or caught; his game holds him at the carrier's back (carryplayer.h)
    bool groupOrders=false;      // group_orders: standard orders taken together by the players at one terminal, through the server (grouporders.h)
    bool shareWorldCargo=false;  // share_world_cargo: the lost cargo the game generates in the open world is one case for the group (caseledger.h `g` cases, worldgen.h); on with case_ledger, "share_world_cargo":false keeps each game's own
    bool shareStoryCases=false;  // share_story_cases: the orders under way here are shared through the group (storycases.h) and their cases through the case ledger
    std::string storyFinish="each",storyEarlyFinish="allow";bool storyFinishMyself=false;   // myself: with story_finish one, this player still hands in every order themselves
    std::string storyLead="each";   // story_lead: each | one. each: nobody is refused a story order; one: one player leads each main or sub order (the order gate refuses the others; it also needs order_gate_apply). The server's rule story_lead may override it
    bool storyDialogs=false;     // story_dialogs: the early-finish questions as dialogs of the game's own (storydialog.h); on with share_story_cases unless "story_dialogs":false
    bool skipBtCamera=false,hideTips=false,skipResults=false,skipLoadingWait=false;std::string skipScenes="off",cargoLabels="all";   // skip_bt_camera, hide_tips, skip_results, skip_loading_wait, skip_scenes off | repeated | all: gone through by themselves for a player who knows them (flow.h)
    std::string cutsceneSkip="each";   // cutscene_skip: each | majority | all | host, how the players in one cutscene skip it (cutscenevote.h)
    unsigned cutsceneVoteSeconds=60,cutsceneWindowSeconds=120;   // cutscene_vote_seconds 10..120, cutscene_window_seconds 10..600
    bool cutsceneState=true;       // cutscene_state: who is in which cutscene, read from each game's sequence and named from the story tables (cutstate.h); read only
    bool cutsceneMoveGround=true,cutsceneMoveUndo=true;   // cutscene_move_ground: the move of a cutscene follow uses the game's ground placement (mode 2); cutscene_move_undo: a fall is retried at the leader's point and undone, a cutscene that never began puts Sam back
    bool cutsceneFollow=true;      // cutscene_follow: a story cutscene one player starts is started in the others' games too (cutfollow.h), used with the server and cutscene_state
    std::string cutsceneWatch="near";   // cutscene_watch: off | near | anywhere, how the others' story cutscenes are watched together (cutwatch.h); the server's rule of the same name may decide
    unsigned cutsceneWatchMetres=120,cutsceneShortSeconds=15;   // cutscene_watch_metres 0..100000 (0: no limit), cutscene_short_seconds 0..600 (0: off): the distance of near, the shortest cutscene that moves anyone
    bool storySteps=true;          // story_steps: the mission graph's steps said to the server as a story event stream, record only (missionsteps.h)
    bool storyFacts=true;          // story_facts: the story facts of the allow-list kept in step through the server's fact set (storyfacts.h); this game's changes are said and the group's read
    bool storyFactsApply=true;     // story_facts_apply: the differences are set with the game's own setters; on with story_facts (proven live 2026-12-16)
    bool orderGate=true,orderGateApply=false;     // order_gate, order_gate_apply: who leads a story order in a shared story (ordergate.h); the detours need the second
    unsigned orderGateWideSeconds=30;             // order_gate_wide_s: how long every story order waits after a followed cutscene (0 off, 300 most)
    bool loginTicketGuard=true;                   // login_ticket_guard: the game's Steam login takes a ticket answer only for its own ticket (loginticket.h); independent of online_server
    bool storyShared=false;                       // story_shared: the launcher put this player in the group's one shared story (storymode.h); false in every other mode
    bool orderHide=true,orderHideApply=false;     // order_hide, order_hide_apply: the cuff's order list follows the group (orderhide.h)
    bool settingMatch=true;                       // setting_match: the difficulty said and compared, a warning only (settingsmatch.h)
    bool subtitleRelay=true,subtitleRelayApply=true;    // subtitle_relay, subtitle_relay_apply: the subtitles shown here said to the group, the group's shown here (subrelay.h; showing on with the relay, proven live 2026-12-16)
    std::string autoLoad;bool skipLogos=false;    // auto_load "TYPE INDEX", skip_logos: the title load and the boot-logo skip (titleflow.h)
    bool titleFlow=false,titleFlowApply=false,titleFlowNewGameLab=false;std::string titleFlowSession;   // title_flow, title_flow_apply, title_flow_newgame_lab (disposable lab opt-in; refused in COOP_RELEASE), title_flow_session: B9 shared-story title flow, on by default with story_shared (titleflow.h)
    bool storyTimers=true;         // story_timers: the mission event timers kept in step through the server, the order's leader as the authority (ordertimers.h)
    bool cutsceneTogether=false;   // cutscene_together: a cutscene waits for the players near, up to the vote seconds
    bool groupRoads=false;       // group_roads: the others' paver materials the server names given into this game's pavers (roadshare.h)     // group_enemies: MULEs down and camps alarmed shared through the server (groupevents.h)      // others_carts: the floating carriers other players tow, sent and shown (carts.h)   // others_vehicles: other players' trucks and bikes shown, and ridden along (othervehicles.h)
    bool groupWear=false;        // group_wear: the durability of shared structures kept in step through the server (groupwear.h)
    bool groupMaterials=false;   // group_materials: materials and repairs put into structures shared through the server (groupsupply.h)
    // With online_server and strand_token: the structures this player's save already holds are offered to that server,
    // one at a time, through the game's own upload, while the server says his older strand may be (offer_strand.h).
    // Off by default; not run live with the mod.
    bool offerStrand=false;
    // Route challenges (route.h, docs/ROUTES.md): the challenge this game runs ("DSR1-...", checked when the config is
    // read; empty: none), and the key that starts and stops recording a route (a virtual-key code; 0, the default: off, as in every start by the launcher).
    std::string route;unsigned routeRecordKey=0;
    bool routeTogether=false;    // route_together: K at the start of the challenge starts it with the players near who run it too (docs/ROUTES.md "Starting together")
    // Jobs (jobs.h, jobrunner.h, docs/reference/features/jobs.md): the runner, off unless asked for (test mode turns it on). `job`: a
    // job to load at the start (a DSJ1- paste string, a DSR1- route challenge or a file name in the mod folder's jobs\);
    // `job_mode` coop or race ("" the job's first). The actions a job may run here: `job_actions` (the highest tier:
    // message, weather, enemies, boss; the launcher sets it from the server's policy), `job_saves` (actions that write the
    // save), `job_arena_fallback` (the temporary private-room trip for a boss, off by default: boss traps are meant for
    // the open-world spawner).
    bool catchFeed=false;        // catch_feed: the catcher notify feed (catchfeed.h), capture only; on with the game provider and game_thread
    bool jobs=false;std::string job,jobMode,jobActions="enemies";bool jobSaves=false,jobArenaFallback=false;
    // job_arena_bosses: titan and whale traps through the arena load (bosstrap.h; on in test mode); job_arena_preload_metres:
    // their arena loaded ahead within this distance of the trap's place (0: when the trap fires; default 500).
    bool jobArenaBosses=false;unsigned jobArenaPreloadMetres=500;
    bool shotSync=true;   // shot_sync: other players' gunfire is seen on every screen (shotsync.h; replay with the game's own CreateBullet, harmless to this world)
    bool warShells=false; // war_shells: the war sections' launchers are observed and the authority's shells are sent on the throw channel (warshell.h); on where it can run (proven live 2026-12-16)
    bool warShellsDraw=false; // war_shells_draw: received war shells drawn (a stand-in carrier with the shell's own trail, whistle and explosion effects; throwprops.h, warshell.h); on with war_shells
    bool warShellsFreeze=false; // war_shells_freeze: this game's launcher is held while another player's game runs it and its shells are drawn here (warshell.h "The freeze"); on with war_shells_draw, acts only with it
    bool throwPropsApply=false; // throw_props_apply: opt-in receiver-only cinematic visual props for exact received throws (throwprops.h); off by default, fails closed on unsupported kinds
    bool throwSend=false; // throw_send: opt-in observation of this game's native throwables, sending its own Sam's grenades and multi-rods (throwsend.h); off by default
    bool hostile=false;unsigned hostileKey=0;std::string hostileDamage="stamina";unsigned hostileAimDegrees=45;   // hostile_damage: the level of hurt this player opted in to (stamina or full)
       // hostile: hostile mode's consent (hostile.h; off, also in test mode); hostile_key: the shove's key (0: puppet.job shove only)
    bool strandbox=false;unsigned strandboxKey=0;   // strandbox: the job editor (jobeditor.h; on in test mode); strandbox_key: its own key (F6 with strandbox; 0: F7 only)
    unsigned jobBoardKey=0;                         // job_board_key: the job board's own key (jobboard.h; 0: F7's Job board only)
    std::string jobToken;      // job_token: the server's job token (jobclient.h): the server's policy, jobs by id, run reports, likes, publishing
    unsigned presenceLogMaxMiB=8;
    unsigned maxLogMb=200;
    TestMode testMode;                  // off unless the config has a test_mode object (game provider and game_thread)
    bool entityListener=false;          // entity_listener: the entity registry hears the world's adds and removals (entityreg.h); off by default, not proven live
    bool testFastTimers=false;          // TEST-ONLY (docs/FAST-TIMERS.md): off by default; refused in release/player builds
    discovery::Options discoveryOptions;
};
// Deliberately small strict flat JSON schema, at most ConfigMax bytes. No paths from JSON are used for writes.
constexpr size_t ConfigMax=8192;   // 4096 until a route challenge (up to about 4000 characters) had to fit
constexpr size_t RouteMax=4000;    // the longest `route` string (route.h BytesMax in base32 with its dashes)
Config parseConfig(const std::string&);
// What game_service switches off (serviceOff holds the keys that were on); parseConfig calls it last.
void serviceOnly(Config&);
// Presence to the relay while nobody is near (the broadcast client's soloPresence). The server learns where a player is
// only from his presence, and a game with nobody near sends none without it: the leaderboards' distances (player_stats),
// the players' map and its HUD markers (player_map) and the place travel goes to would keep him where he last had
// someone near.
inline bool soloPresence(const Config& c){
#ifndef MUTANT_CONFIG_SOLO_PRESENCE
    return c.playerStats||c.playerMap||c.travel;
#else
    return c.playerStats;
#endif
}
// A numeric IPv4 address a server or player may have: loopback 127.0.0.0/8, or any unicast address (LAN, a VPN such as
// Tailscale, or public). Refuses names, 0.0.0.0/8, broadcast, multicast and reserved 240/4. Host byte order.
std::optional<uint32_t> peerAddress(const std::string&);
// A private online server's sign-in address: "http://A.B.C.D:PORT/path" with A.B.C.D loopback (127/8) or exactly
// `server` when one is listed (host byte order; 0 = none), and a path of letters, digits and / _ - . only. Returns it
// unchanged, or nullopt.
constexpr size_t OnlineAddressMax=120;
std::optional<std::string> onlineAddress(const std::string& url,uint32_t server=0);
// The server's API path of an online_server address: the part before the sign-in, "[/PREFIX][/k/NAME|/t/TICKET]/auth/ds",
// without the account: "/PREFIX", or "" without a prefix. nullopt for an address of another form.
std::optional<std::string> serverApiBase(const std::string& url);
}
