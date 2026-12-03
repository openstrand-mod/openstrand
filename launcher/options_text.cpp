#include "options_text.h"
#include <cstring>

// Every line is for a player: plain words, no internal names. The check in options_text_test.cpp fails when a control of
// main.cpp or a key of launcher.ini has no entry here, when an entry is empty, too long or names an internal key.
namespace launcher::optiontext {
namespace {
using W=When;using H=Who;using S=Status;
#ifndef MUTANT_OPTIONS_TABLE_SHORT
const std::vector<Option> base{
    // ---- Play
    {"Name","name","Your name","The name the other players see with your character.",W::NextGame,H::Me,S::Plain},
    {"Host","","Host a game","Start a game for friends to join. Below, choose a shared story or each our own story on a group server, or the legacy two-player lobby.",W::Now,H::Me,S::Plain},
    {"Join","","Join a friend","Join a game a friend hosts, with their invite code or a host found on your network.",W::Now,H::Me,S::Plain},
    {"Solo","","Play solo","Start the game with OpenStrand but nobody else. Nothing waits for another player.",W::Now,H::Me,S::Plain},
    {"PubChoice","","Public servers","Pick a server from a public list, see how quickly each one answers and join it.",W::Now,H::Me,S::InDevelopment},
    {"","choice","Last mode","Remembers whether you last chose to host, join, play solo or use a public server, so the launcher opens on it.",W::NextStart,H::Me,S::Plain},
    {"Paste","","Invite or address","Where to join. Paste a friend's invite code, an OpenStrand link, an address or a Tailscale name.",W::Click,H::Me,S::Plain},
    {"Rows","","Games found","The games found on your network or Tailscale. Select one, then use the main button to join it.",W::Click,H::Me,S::Plain},
    {"Primary","","Main button","Does what the chosen mode says: opens a lobby, joins, starts solo play or joins the selected public server.",W::Click,H::Me,S::Plain},
    {"PubAddr","directory","List address","The address of the list of public servers. No list is built in: paste the address of one you trust. Only the request for the list is sent.",W::Now,H::Me,S::InDevelopment},
    {"PubRefresh","","Refresh","Asks the list for its servers again and measures how quickly each one answers.",W::Click,H::Me,S::InDevelopment},
    {"PubRegion","","Region","Shows only the servers of one region. The best-server button chooses among them.",W::Now,H::Me,S::InDevelopment},
    {"PubQuick","","Join the best server","Asks the list for the least busy server of your region and joins it.",W::Click,H::Me,S::InDevelopment},
    {"PubRows","","Public servers","The servers of the list, with their players and how quickly they answered. Select one and use the main button.",W::Click,H::Me,S::InDevelopment},
    {"VoiceMute","","Mute","Stops sending your voice to the others until you click it again. You still hear them.",W::Now,H::Me,S::InDevelopment},
    {"VoiceDeafen","","Deafen","Stops playing the others' voices and your own until you click it again.",W::Now,H::Me,S::InDevelopment},
    {"VoiceStop","","Stop voice","Turns proximity voice off for this game. Choose a voice mode in Settings to use it again.",W::Now,H::Me,S::InDevelopment},
    {"Strand","","My strand on this server","Opens your choices on this group server: what of your builds you share, which of your friends you see and who sees you.",W::Click,H::Me,S::Plain},
    {"Owner","","Server owner","Opens the controls of the server you host: its players, what waits for your review and its rules.",W::Click,H::Host,S::Plain},
    {"Invite","","Invite code","The code friends paste under Join a friend to join you. Anyone who has it can join, so share it only with people you want.",W::Now,H::Host,S::Plain},
    {"Copy","","Copy invite","Copies your invite code so you can send it to your friends.",W::Click,H::Me,S::Plain},
    {"Leave","","Leave lobby","Closes the lobby, or leaves the one you joined, without starting the game.",W::Click,H::Me,S::Plain},
    {"Ready","","Ready","Tells the host you are ready to start. Click it again to take it back.",W::Click,H::Me,S::Plain},
    {"HostSave","","Start from the host's save","Starts your game from the host's co-op save instead of your own. Your own co-op saves are kept in a backup folder.",W::NextGame,H::Me,S::Plain},
    {"HostShared","host_story","Shared story","This PC runs the group server and everyone plays the same story. A friend who joins starts from your newest save the first time, then continues their own. Your newest save is kept on the server.",W::AsHost,H::Host,S::InDevelopment},
    {"HostOwn","","Each our own story","This PC runs the group server and everyone plays their own story with their own saves. Players who are near each other see each other.",W::AsHost,H::Host,S::Experimental},
    {"HostLegacy","","Two players, direct connection (legacy)","The older way for two players: a lobby over a direct connection with no server. It works as before. Settings has the same choice.",W::AsHost,H::Host,S::Plain},
    {"PlayChange","","Change playthrough","Opens the list of your playthroughs. A playthrough is one story with its own saves. You can switch, start a new one, rename, remove, or undo the last host save.",W::Click,H::Me,S::InDevelopment},
    {"PtList","","Playthroughs","Your stories, each with its own saves: its kind, the place and play time of its newest save, and when you last played it. Select one to read about it.",W::Click,H::Me,S::InDevelopment},
    {"PtStart","","When you join its server","For a story that belongs to a group server: which save it starts from. A server can decide this for all its players, and then the host decides.",W::NextGame,H::Me,S::InDevelopment},
    {"PtDetail","","About this playthrough","What the selected playthrough is, its newest save, what it starts from on a server, and how many earlier save sets are kept in its history.",W::Click,H::Me,S::InDevelopment},
    {"PtClose","","Close","Closes this window. Everything you did here is already done and saved.",W::Click,H::Me,S::InDevelopment},
    {"PtName","","Name","The name for a new playthrough, or the new name for the selected one. Only you see it.",W::Click,H::Me,S::InDevelopment},
    {"PtNew","","New playthrough","Makes an empty playthrough with the name you typed. Your other playthroughs keep their saves. Use this playthrough then starts a new story in it.",W::Click,H::Me,S::InDevelopment},
    {"PtRename","","Rename","Gives the selected playthrough the name you typed. Its saves are not touched.",W::Click,H::Me,S::InDevelopment},
    {"PtUse","","Use this playthrough","Makes the selected playthrough the one you play. The one you leave keeps its saves, and nothing is deleted. Not while the game runs.",W::Click,H::Me,S::InDevelopment},
    {"PtUndo","","Undo last host save","Puts back the save that the last host save replaced in the selected playthrough. The save that is there now goes to its history.",W::Click,H::Me,S::InDevelopment},
    {"PtRemove","","Remove (to the trash)","Moves the selected playthrough with its saves to the trash folder. Nothing is deleted, and the one you are playing cannot be removed.",W::Click,H::Me,S::InDevelopment},
    // ---- Saves
    {"OpenSaves","","Open co-op save folder","Shows the folder where your co-op saves are kept. Co-op play never writes to your ordinary saves.",W::Click,H::Me,S::Plain},
    {"BackUp","","Back up co-op saves","Copies your co-op saves into a backup folder, so you can go back to them.",W::Click,H::Me,S::Plain},
    {"Import","","Copy my Steam saves into co-op","Copies your ordinary saves into the co-op folder as a starting point. The ordinary saves stay as they are.",W::Click,H::Me,S::InDevelopment},
    {"TestList","","Test saves","Saves made for testing: a new game, or a game far along. They are used only for co-op play.",W::Click,H::Me,S::Plain},
    {"UseTest","","Use this test save","Puts the selected test save in your co-op folder. The save you had there is kept in a backup folder.",W::Click,H::Me,S::Plain},
    {"GetTest","","Get test saves","Opens the page in your browser where the test saves can be downloaded. Nothing is installed until you choose a save.",W::Click,H::Me,S::Plain},
    // ---- Challenges
    {"ChRecorded","","Recorded routes","The routes you recorded in the game with K, newest first. Select one to give it rules.",W::Click,H::Me,S::Experimental},
    {"ChName","","Challenge name","The name other players see for this challenge.",W::Click,H::Me,S::Experimental},
    {"ChWidth","","Corridor","How wide the allowed path around the route is, in metres. Leaving it for too long fails the run.",W::Click,H::Me,S::Experimental},
    {"ChStart","","Start zone","The size of the circle around the start, in metres. The clock starts when you leave it into the corridor.",W::Click,H::Me,S::Experimental},
    {"ChFinish","","Finish zone","The size of the circle around the finish, in metres. Reaching it ends the run.",W::Click,H::Me,S::Experimental},
    {"ChGrace","","Grace","How many seconds you may stay outside the corridor before the run fails.",W::Click,H::Me,S::Experimental},
    {"ChTime","","Time limit","The minutes a run may take. 0 means no limit.",W::Click,H::Me,S::Experimental},
    {"ChCases","","Cases to carry","The fewest cases you must carry during the run. 0 means no rule.",W::Click,H::Me,S::Experimental},
    {"ChVehicles","","No vehicles","Forbids bikes, trucks and riding along on another player's vehicle during the run.",W::Click,H::Me,S::Experimental},
    {"ChCopy","","Copy string","Copies the challenge as a line of text that you can send to anyone, who can then paste it to run it.",W::Click,H::Me,S::Experimental},
    {"ChUse","","Run it next game","Makes this challenge the one your next game runs.",W::NextGame,H::Me,S::Experimental},
    {"ChPublish","","Publish on the group server","Puts the challenge on your group server for its players to run, if the server's rules allow it.",W::Click,H::Me,S::Experimental},
    {"ChPaste","","Paste a challenge","Where you paste the text of a challenge someone sent you.",W::Click,H::Me,S::Experimental},
    {"ChServer","","Server's challenges","The challenges published on your group server. Select one to run it.",W::Click,H::Me,S::Experimental},
    {"ChRefresh","","Refresh the server's challenges","Asks your group server for its challenges again.",W::Click,H::Me,S::Experimental},
    {"ChRun","","Run this challenge next game","Makes the challenge you pasted or selected the one your next game runs.",W::NextGame,H::Me,S::Experimental},
    {"ChClear","","Run no challenge","Your next game runs no challenge.",W::NextGame,H::Me,S::Experimental},
    {"ChResults","","Your runs","Your finished runs. A run of a challenge from the server can be sent to its board.",W::Click,H::Me,S::Experimental},
    {"ChSend","","Send to server","Sends the selected run to the board of its challenge on the group server.",W::Click,H::Me,S::Experimental},
    {"","challenge","Chosen challenge","The challenge your next game runs. It is cleared with Run no challenge.",W::NextGame,H::Me,S::Plain},
    // ---- Jobs
    {"JSort","","Sort jobs","Chooses the order of the job list.",W::Now,H::Me,S::Experimental},
    {"JFilter","","Filter jobs","Shows only the jobs of one kind.",W::Now,H::Me,S::Experimental},
    {"JRefresh","","Refresh jobs","Asks your group server for its jobs again.",W::Click,H::Me,S::Experimental},
    {"JList","","Jobs","The jobs on your group server. Select one to read its details and rules.",W::Click,H::Me,S::Experimental},
    {"JDetails","","Job details","What the selected job does and which rules of your server it needs.",W::Click,H::Me,S::Experimental},
    {"JPaste","","Paste a job","Where you paste a job someone sent you.",W::Click,H::Me,S::Experimental},
    {"JImport","","Import a job","Reads the pasted job and shows what it does. The server's rules still decide whether it may run.",W::Click,H::Me,S::Experimental},
    {"JCopy","","Copy a job","Copies the selected job as a line of text that you can send to anyone.",W::Click,H::Me,S::Experimental},
    {"JLike","","Like","Gives the selected job a like.",W::Click,H::Me,S::Experimental},
    {"JUnlike","","Unlike","Takes your like back from the selected job.",W::Click,H::Me,S::Experimental},
    {"JMode","","How to play it","Chooses how the job is played: together, as a race or as a hostile race where runners may shove each other.",W::Click,H::Me,S::Experimental},
    {"JQueue","","Queue for next launch","Makes the selected job start with your next game on this server, if its rules allow it.",W::NextGame,H::Me,S::Experimental},
    {"JClear","","Clear queue","Takes the queued job away. Your next game starts without it.",W::NextGame,H::Me,S::Experimental},
    {"","queued_job","Queued job","The job your next game on a group server starts. It is cleared once the game has started.",W::NextGame,H::Me,S::Plain},
    {"","queued_job_server","Server of the queued job","The server the queued job was chosen on. The job starts only there.",W::NextGame,H::Me,S::Plain},
    {"","queued_job_mode","Mode of the queued job","How the queued job is played: together, as a race or as a hostile race.",W::NextGame,H::Me,S::Plain},
    // ---- Settings
    {"GamePath","game","Game folder","The folder of the game that OpenStrand starts. With Steam it must be the folder Steam has registered.",W::NextStart,H::Me,S::Plain},
    {"YourColour","your_colour","Your colour","The colour you ask the group server for. Automatic keeps the colour the server gave you.",W::NextGame,H::Me,S::Unfinished,"the game does not draw it on your character, name tag or the map yet"},
    {"OthersDrawn","others_drawn","Other players shown","How many of the nearest other players are drawn as full characters, from 0 to 32. More cost frame rate. The rest show on the map.",W::NextGame,H::Me,S::Plain},
    {"Port","port","Game port","The network port a game you host uses, with the next one. Change it only if another program needs the default.",W::NextGame,H::Me,S::Plain},
    {"Lan","lan","Find games on my network","Lets the launcher look for games on your own network, and lets players there find yours. Turn it off if you share the network with strangers.",W::Now,H::Me,S::Plain},
    {"Tailscale","tailscale","Find friends on Tailscale","Lets the launcher look for games among your Tailscale friends, and lets them find yours.",W::Now,H::Me,S::Plain},
    {"Privacy","privacy","Invite only","When you host a two-player lobby, nobody can join from the list of games found. Friends need your invite code.",W::AsHost,H::Host,S::Plain},
    {"World","world","Shared world","In a two-player lobby, uses the game's own online layer through your own server, so you see each other's ladders and cairns.",W::AsHost,H::Host,S::Experimental},
    {"LegacyLobby","legacy_lobby","Two players, direct (legacy)","Host a game opens the older two-player lobby over a direct connection instead of running a group server. Leave it off to host a group server, which is the way to play now.",W::AsHost,H::Host,S::Plain},
    {"","group_secret","Group key","A secret number that makes your group's invite the same every time. Do not change it, or your friends need a new invite.",W::AsHost,H::Host,S::Plain},
    {"","player_id","Player number","A random number the launcher made once so servers can tell players apart. It says nothing about you. Do not change it.",W::NextGame,H::Me,S::Plain},
    {"BuildReceived","build_received","Build other players' structures","Builds the structures the server hands your game at once, even where the game's own spacing and area checks would stop them. One may overlap something in your world.",W::NextGame,H::Me,S::Plain},
    {"TestModeBox","test_mode","Test mode","For testing: unlimited materials, stamina and blood in your solo and two-player games. The game does not play as it should. A server's rules decide for its games.",W::NextGame,H::Me,S::Experimental},
    {"NewGroupFeatures","new_group_features","New group-play features","Turns on signals, shouts, blood rescue, cargo hand-over, lost-cargo notices, structure materials and signs in group play.",W::NextGame,H::Group,S::InDevelopment},
    {"AdvancedBox","show_advanced","Show advanced settings","Shows the settings few players need: ports, the two-player lobby, test mode, jobs and the rules of a new world.",W::Now,H::Me,S::Plain},
    {"PublishJobs","publish_jobs","Publish jobs from Strandbox","Lets your game publish jobs to the group server and report runs. The start fails if the server refuses.",W::NextGame,H::Me,S::Experimental},
    {"PortMapBox","port_mapping","Open my router's port","While you host, asks your router to forward the port so friends outside your home can join. The router is asked to close it again when you stop.",W::AsHost,H::Host,S::InDevelopment},
    {"GroupPolicy","group_policy","Rules of a new group world","Which rules a new group world starts with: friends share everything, a solo archive keeps one player, public asks for members and review. A world that exists keeps its rules.",W::AsHost,H::Host,S::Plain},
    {"VoiceMode","voice_mode","Proximity voice","Talk to players near you in the game. Push to talk sends while you hold the key; voice activation sends when you speak. The server must allow it.",W::NextGame,H::Me,S::InDevelopment},
    {"VoicePtt","voice_ptt","Push-to-talk key","The key you hold to talk when the mode is push to talk.",W::NextGame,H::Me,S::InDevelopment},
    {"VoiceVolume","voice_volume","Voice volume","How loud the other players' voices are, in percent.",W::Now,H::Me,S::InDevelopment},
    {"VoiceInput","voice_input","Microphone","The microphone that your voice is taken from.",W::NextGame,H::Me,S::InDevelopment},
    {"VoiceOutput","voice_output","Playback device","The speakers or headset the other players' voices play on.",W::NextGame,H::Me,S::InDevelopment},
    {"Protocol","","Open invite links here","Makes links that start with openstrand:// open in this launcher, for your Windows user only.",W::Click,H::Me,S::Plain},
    // ---- Group settings (new)
    {"StyleStory","","Story with friends","Recommended. Sets the group settings for friends who play the story together: one set of an order's cases is enough, finishing early needs agreement, cutscenes are voted on.",W::NextGame,H::Group,S::Plain},
    {"StyleTogether","","Stay together","Sets the group settings for a group that does everything side by side: every case is needed and everyone votes. One player who is away holds up the others.",W::NextGame,H::Group,S::Plain},
    {"StyleOwn","","Own pace","Sets the group settings so that you see each other but deliver alone, and nobody waits for anybody.",W::NextGame,H::Me,S::Plain},
    {"StyleAll","","Try everything","Turns on every finished group setting, for testers. Back up your saves first.",W::NextGame,H::Group,S::Plain},
    {"StyleReset","","Use the recommended settings","Puts every group setting back to the recommended style. Your keys and distances stay as they are.",W::Click,H::Me,S::Plain},
    {"StyleForAll","style_for_all","Everyone uses my choices","When you host a group server, everyone who joins uses your group settings for that session. Quick chat, gestures, the player list and keys stay theirs. Their saved settings are not changed.",W::AsHost,H::Host,S::Plain},
    {"","style_was_set","Style set on the server","Remembers that this launcher set the play style of your server, so that turning it off can take it back.",W::AsHost,H::Host,S::Plain},
    {"ShowAllBox","show_all_settings","Show every setting","Shows each group setting with what your present choice means. Off shows only the style.",W::Now,H::Me,S::Plain},
    {"StoryCases","share_story_cases","Split story cargo","Friends with the same story order under way share out its cases. A friend's hand-in waits at your destination for you to hand in. The choices below need this on. The host may have set this.",W::NextGame,H::Group,S::Experimental},
    {"StoryTake","story_take_cases","Cases when you take an order","Taking a story order friends already carry cases for: keep all its cases, or leave out the ones a friend carries. Needs Split story cargo. Has no effect while the case ledger is on. The host may have set this.",W::NextGame,H::Group,S::Experimental},
    {"StoryDelivered","story_delivered_cargo","Cases others delivered","A friend hands in a case you also carry: it is taken from your load, or you keep it. Needs Split story cargo. Has no effect while the case ledger is on. The host may have set this.",W::NextGame,H::Group,S::Experimental},
    {"StoryLast","story_last_case","Last case","The last case while a friend still carries it: wait for their hand-in, or have it made at your destination. Needs Split story cargo. Has no effect while the case ledger is on. The host may have set this.",W::NextGame,H::Group,S::Experimental},
    {"StoryFinish","story_finish","Finish story orders","Finish alone, meet at your destinations first, or let the story host hand in and be offered their save at your next start (present saves are kept). Needs Split story cargo. The host may have set this.",W::NextGame,H::Group,S::Plain},
    {"StoryEarly","story_early_finish","Finishing early","Handing in a story order with cases missing: as the game allows, only when every friend with the order agrees (hold F10), or only with every case. Needs Split story cargo. The host may have set this.",W::NextGame,H::Group,S::Plain},
    {"CutsceneSkip","cutscene_skip","Skipping cutscenes","Players in the same cutscene vote to skip it, or each skips alone. Holding F10 for 3 seconds always skips it for you alone. The host may have set this.",W::NextGame,H::Group,S::Experimental},
    {"CutsceneVote","cutscene_vote_seconds","Waiting for votes","How many seconds, from 10 to 120, you wait for the others to vote before you can skip alone. Does nothing while everyone skips alone.",W::NextGame,H::Group,S::InDevelopment},
    {"CutsceneWindow","cutscene_window_seconds","Players in a cutscene together","How many seconds apart, from 10 to 600, players can enter the same cutscene and still vote together. Does nothing while everyone skips alone.",W::NextGame,H::Group,S::Experimental},
    {"QuickChatBox","quick_chat","Quick chat wheel","Hold X in the game to pick one of eight fixed lines to say to the group. Needs text chat on the server.",W::NextGame,H::Me,S::InDevelopment},
    {"Spectate","spectate","Watch other players' deliveries","Watch a player near you make a delivery through their view, from the player list (hold O). Needs Player list and other players shown.",W::NextGame,H::Me,S::Experimental},
    {"StoryBosses","group_bosses","Story bosses together","Players near each other fight a story boss together, with one health bar for all of them.",W::NextGame,H::Group,S::Experimental},
    {"FightsHost","host_fights","Offer my fights","A fight with catchers in your game is offered to the players near you, who may join as visitors.",W::NextGame,H::Group,S::Experimental},
    {"FightsJoin","join_fights","Join offered fights","Your game joins a fight that a player near you offers, as a visitor.",W::NextGame,H::Group,S::Experimental},
    {"EnemyPos","group_enemy_positions","MULEs in the same place","The players near each other see the MULEs of a camp in the same places. Needs the server to share enemies.",W::NextGame,H::Group,S::Experimental},
    {"EnemyAuth","group_enemy_authority","MULEs react to every Sam","The MULEs and Homo Demens of a camp go for the player they would fight, in whichever game, and hits count for everyone. Needs the server to share enemies and other players shown.",W::NextGame,H::Group,S::Experimental},
    {"BodyDetail","body_detail_metres","Simple characters beyond","Beyond this distance, in metres, other players' characters cast no shadow and have no cloth. 0 never simplifies. This saves frame rate.",W::NextGame,H::Me,S::Plain},
    {"BodyHide","body_hide_metres","Hidden characters beyond","Beyond this distance, in metres, other players' characters are hidden and shown as markers. 0 never hides. This saves frame rate.",W::NextGame,H::Me,S::Plain},
    // ---- Group settings: the built features that had no control (owner, 2026-12-01: every built option is shown; only
    // an unfinished feature is labelled, and the label says what is missing)
    {"GroupPullFree","group_pull_free","Help a caught player struggle free","Press N next to a player caught by a BT to help him struggle free, or to give blood to one who is down. Needs other players shown.",W::NextGame,H::Group,S::Experimental},
    {"GroupCarry","group_carry","Carry a player who is down","Press H next to a player who is down or caught to carry him, and again to set him down. Needs other players shown. H is also the default key for handing over cargo.",W::NextGame,H::Group,S::Experimental},
    {"GroupLoad","group_load","Load cargo onto a friend's vehicle","Press the hand-over key next to another player's truck, bike or carrier to load the cargo you hold onto it. Needs cargo hand-over (New group-play features) and other players shown.",W::NextGame,H::Group,S::Experimental},
    {"GestureBox","gestures","Gestures","Keys 1 to 5 on the number pad make your character gesture, and the players near you see it. Group play only.",W::NextGame,H::Me,S::Experimental},
    {"GroupRoster","group_roster","Player list","Hold O to list the players on the server with distance and state. [ and ] mark one and show where he is; the camera does not follow him. Needs other players shown.",W::NextGame,H::Me,S::Experimental},
    {"GroupScan","group_scan","Share Odradek scans","When you scan, the players near you are told what it found, as a message and marks. Needs other players shown.",W::NextGame,H::Group,S::Unfinished,"the game's own scan reveal is not shown for another player's scan"},
    {"GroupMarkers","group_markers","Share map pins","The pins you put on your map show on the other players' maps with your name, and theirs on yours. The server's map rule must allow it.",W::NextGame,H::Group,S::Experimental},
    {"OthersDeath","others_death_pose","Death animation of others","Another player who dies is shown collapsing and lying where he fell, instead of standing. Needs other players shown.",W::NextGame,H::Me,S::Unfinished,"the last real game showed nothing when a player died; the fix has not run in a game since"},
    {"RiderPose","rider_pose","Seated riders","A player who rides along on a truck or bike (J) sits in the seat and is set down beside it, instead of standing on it. Needs other players shown.",W::NextGame,H::Me,S::Experimental},
    {"VehiclePush","vehicle_push","Solid vehicles","Other players' vehicles are solid: you cannot walk through them, and your own vehicle is moved out of theirs. Needs other players shown.",W::NextGame,H::Me,S::Experimental},
    {"ParkedVehicles","parked_vehicles","Vehicles left for the others","A truck or bike you leave for 3 seconds is offered to the other players. The first to get in takes it. The server's cargo rule must allow it.",W::NextGame,H::Group,S::Experimental},
    {"GroupVoidouts","group_voidouts","Share voidout craters","A crater left by a voidout appears in the other players' games at the same place. Needs a group server that shares enemies.",W::NextGame,H::Group,S::Experimental},
    {"GroupFootpaths","group_footpaths","Footpaths walked together","Paths other players walked are asked for and handed to your game, the most walked first. The server's footpath rule must allow it.",W::NextGame,H::Group,S::Experimental},
    {"GroupWear","group_wear","Timefall wear in step","A shared structure wears the same in every game: yours follows the builder's. Needs a group server that shares structures.",W::NextGame,H::Group,S::Experimental},
    {"GroupZiplines","group_ziplines","Ziplines across players","The ziplines other players built join your network: broken links are repaired and levels are shared. Needs Build other players' structures in Settings.",W::NextGame,H::Group,S::Experimental},
    {"GroupBoard","group_board","Shared delivery board","Press P, then Next page, to see the other players' active orders with destination and cargo. The server's board rule must allow it.",W::NextGame,H::Group,S::Experimental},
    {"GroupReplays","group_replays","Boss Battle replays together","A Boss Battle replay you start also starts in the private room of players who chose this, with one boss life for all. Needs a group server that shares enemies.",W::NextGame,H::Group,S::Experimental},
    {"BossReplays","group_boss_replays","Story boss on demand","Fight a whale or titan Boss Battle replay together as a story boss, without the story save. Needs Story bosses together.",W::NextGame,H::Group,S::Experimental},
    {"FightHandoff","fight_handoff","Fights carry on when a player leaves","When the player who offered a fight leaves, another player in it takes it over. Needs Offer my fights or Join offered fights.",W::NextGame,H::Group,S::Experimental},
    {"RouteKey","route_record_key","Key to record a route","The key that records a route in the game and starts a challenge at its start. K is the default. F2, J, F9 and the hand-over key cannot be used, and a key the mod already uses is warned about.",W::NextGame,H::Me,S::Plain},
    {"BoardKey","job_board_key","Key for the job board","A key that opens the job board in the game, besides the menu on F7. Off keeps F7 only. Needs jobs: queue one or turn on Publish jobs from Strandbox.",W::NextGame,H::Me,S::Plain},
    {"HandoverKey","handover_key","Key to hand cargo over","The key that hands your cargo to the player next to you, takes what he offers and loads cargo onto a friend's vehicle. H is the default. J, F9 and the route key cannot be used. Needs New group-play features.",W::NextGame,H::Me,S::Plain},
    {"HostileKey","hostile_key","Key to shove in a hostile race","A key that shoves a nearby runner in a hostile race. Off leaves only the job's own shove. Needs a job queued as hostile.",W::NextGame,H::Me,S::Plain},
    {"StrandboxKey","strandbox_key","Key for Strandbox","A key that opens Strandbox, the job editor, in the game, besides the menu on F7. F6 is the default. Off keeps F7 only. Needs Publish jobs from Strandbox in Settings.",W::NextGame,H::Me,S::Plain},
    // ---- About
    {"Guide","","Quick guide","Opens the short guide to the launcher. F1 does the same.",W::Click,H::Me,S::Plain},
    {"Home","","Project and issue tracker","Opens the OpenStrand page in your browser, where you can report a problem.",W::Click,H::Me,S::Plain},
    {"Diagnose","","Send diagnostics","Saves a zip of logs for a bug report on your desktop. Nothing is uploaded. Look inside before you share it.",W::Click,H::Me,S::Plain},
    {"Remove","","Remove OpenStrand","Takes OpenStrand out of the game folder. Your co-op saves and settings stay.",W::Click,H::Me,S::Plain},
    {"UpdateCheck","","Check for updates","Asks the release page whether a newer version exists. Nothing about you is sent.",W::Click,H::Me,S::InDevelopment},
    {"UpdateInstall","","Download and install","Downloads the newer version, checks it and installs it.",W::Click,H::Me,S::InDevelopment},
    {"UpdateSkip","update_skipped","Skip this version","Stops the launcher from offering this version again. A later one is still offered.",W::Click,H::Me,S::InDevelopment},
    {"UpdateAuto","update_check","Check once a day","Asks the release page for a newer version once a day. Nothing about you is sent.",W::NextStart,H::Me,S::InDevelopment},
    {"UpdatePre","update_prereleases","Offer pre-releases","Also offers release candidates, which are newer but less tested.",W::NextStart,H::Me,S::InDevelopment},
    {"","update_last","Last update check","When the launcher last asked for a newer version. It decides when the daily check is due.",W::NextStart,H::Me,S::InDevelopment},
    {"","max_log_mb","Log size limit","The most disk space, in megabytes, that the launcher's and the game's logs may use. Only this file sets it.",W::NextStart,H::Me,S::Plain},
};
#else
const std::vector<Option> base{{"Name","name","Your name","The name the other players see.",W::NextGame,H::Me,S::Plain}};
#endif

// The entries, with the faults the check's mutants put in (each must make options_text_test fail).
const std::vector<Option>& table(){
    static const std::vector<Option> t=[]{
        std::vector<Option> v=base;
        for(auto& o:v){
            (void)o;
#ifdef MUTANT_OPTIONS_EMPTY_TEXT
            if(!std::strcmp(o.control,"Lan"))o.what="";
#endif
#ifdef MUTANT_OPTIONS_JARGON
            if(!std::strcmp(o.control,"Port"))o.what="The network port (udp_port) a game you host uses.";
#endif
#ifdef MUTANT_OPTIONS_LONG
            if(!std::strcmp(o.control,"Name"))o.what="The name the other players see with your character, in every game you start from this launcher, in every lobby you open and on every server that you join, including servers that you have never heard of and servers that other people run for their friends, and the name stays until you change it again here or in the settings file of the launcher.";
#endif
#ifdef MUTANT_OPTIONS_MISSING_INI
            if(!std::strcmp(o.ini,"port_mapping"))o.ini="port_mapped";
#endif
#ifdef MUTANT_OPTIONS_MISSING_CONTROL
            if(!std::strcmp(o.control,"StoryCases"))o.control="StoryCasesBox";
#endif
#ifdef MUTANT_OPTIONS_COLOUR_PLAIN
            if(!std::strcmp(o.control,"YourColour"))o.status=Status::Plain;
#endif
#ifdef MUTANT_OPTIONS_SCAN_NO_MISSING
            if(!std::strcmp(o.control,"GroupScan"))o.missing="";
#endif
#ifdef MUTANT_OPTIONS_TRIED_WORDS
            if(!std::strcmp(o.control,"Spectate"))o.what="Lets you watch a player near you make a delivery. Not yet tried in a real game.";
#endif
#ifdef MUTANT_OPTIONS_DEATH_PLAIN
            if(!std::strcmp(o.control,"OthersDeath")){o.status=Status::Plain;o.missing="";}
#endif
#ifdef MUTANT_OPTIONS_STORY_NEEDS
            if(!std::strcmp(o.control,"StoryTake"))o.what="Taking a story order friends already carry cases for: keep all its cases, or leave out the ones a friend carries. The host may have set this.";
#endif
#ifdef MUTANT_OPTIONS_HANDOVER_DEFAULT
            if(!std::strcmp(o.control,"HandoverKey"))o.what="The key that hands your cargo to the player next to you. Needs New group-play features.";
#endif
#ifdef MUTANT_OPTIONS_GROUP_LOAD_NEEDS
            if(!std::strcmp(o.control,"GroupLoad"))o.what="Press H next to another player's truck, bike or carrier to load the cargo you hold onto it.";
#endif
#ifdef MUTANT_OPTIONS_BUILT_LABELLED
            if(!std::strcmp(o.control,"GroupCarry")){o.status=Status::Unfinished;o.missing="a part that is not named here";}
#endif
#ifdef MUTANT_OPTIONS_STORY_HOST
            if(!std::strcmp(o.control,"StoryCases"))o.what="Players share story cargo.";
#endif
#ifdef MUTANT_OPTIONS_STORY_STATUS
            if(!std::strcmp(o.control,"StoryCases")){o.status=Status::Unfinished;o.missing="the story finish is not wired in the mod yet";}
#endif
#ifdef MUTANT_OPTIONS_STORY_WHO
            if(!std::strcmp(o.control,"StoryCases"))o.who=Who::Me;
#endif
        }
        return v;
    }();
    return t;
}
std::string whenText(When w){
    switch(w){
    case When::Now:return "Takes effect now.";
    case When::NextGame:return "Takes effect the next time you start the game.";
    case When::AsHost:return "Applies only when you host.";
    case When::Click:return "Happens when you click it.";
    case When::NextStart:return "Takes effect the next time you open the launcher.";
    }
    return {};
}
std::string whoText(Who w){
    switch(w){
    case Who::Me:return "Affects only you.";
    case Who::Group:return "Everyone in the group must choose the same.";
    case Who::Host:return "The host decides for the group.";
    }
    return {};
}
std::string statusText(const Option& o){
    if(o.status==Status::Unfinished)return std::string("Unfinished: ")+o.missing+".";
    return {};
}
}

const std::vector<Option>& all(){return table();}
const Option* forControl(const std::string& control){
    if(control.empty())return nullptr;
    for(auto& o:table())if(control==o.control)return &o;
    return nullptr;
}
const Option* forIni(const std::string& key){
    if(key.empty())return nullptr;
    for(auto& o:table())if(key==o.ini)return &o;
    return nullptr;
}
std::string help(const Option& o){
    std::string s=o.what;
#ifndef MUTANT_OPTIONS_NO_STATUS
    auto st=statusText(o);if(!st.empty())s+=" "+st;
#endif
#ifndef MUTANT_OPTIONS_NO_WHO
    s+=" "+whoText(o.who);
#endif
#ifndef MUTANT_OPTIONS_NO_WHEN
    s+=" "+whenText(o.when);
#endif
    return s;
}
std::string helpLine(const std::string& control){
    auto o=forControl(control);
    if(!o)return {};
    return std::string(o->label)+": "+help(*o);
}
}
