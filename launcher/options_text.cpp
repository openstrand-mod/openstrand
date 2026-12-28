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
    {"Host","","Host a game","Start a game for friends to join on a group server: a shared story or each our own story.",W::Now,H::Me,S::Plain},
    {"Join","","Join a friend","Join a game a friend hosts with their invite code, link or address.",W::Now,H::Me,S::Plain},
    {"Solo","","Play solo","Start the game with OpenStrand but nobody else. The Strandbox works too: F6 builds and tries jobs; publishing one needs a server.",W::Now,H::Me,S::Plain},
    {"Normal","","The normal game","Start the game as it is, with your own saves and its own online service, and only the comfort switches you turn on. Nothing of co-op is in it.",W::Now,H::Me,S::Plain},
    {"NormalBtCamera","","No camera swing at BTs","When BTs are near, the picture stays where you look; the scanner still points at them. It turns on the game's own option for it. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalTips","","No tip cards","The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalResults","","Pages after a delivery go by themselves","The score, the likes and the grade after a delivery run through without a key. You still get all of it. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalLoading","","Loading screens close by themselves","A loading screen that is done goes away without a key. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalKnown","","Skip scenes the game repeats","Scenes the game shows again and again, as handing in an order, the private room and the lift, are skipped by themselves; new ones play. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalAll","","Skip every cutscene","Every cutscene that can be skipped is skipped by itself, the story too. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalFew","","Fewer labels on loaded cargo","On your vehicles and carriers one package of each kind keeps its name and light, the rest have none. Cargo on the ground is marked as before. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"NormalNone","","No labels on loaded cargo","Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before, and so is the vehicle. The same switch as in Group settings.",W::NextGame,H::Me,S::New},
    {"PubChoice","","Play online","Play on the main OpenStrand server with everyone: your own story and save, and matches and deliveries other players made. No invite is needed.",W::Now,H::Me,S::New},
    {"OnlineReady","online_save","Ready-made: everything unlocked","Online you play a finished save: the whole map is open and you have all the gear. It gives away how the story ends. It is fetched once (2 MB) and kept apart from your own story, which is active again when you stop.",W::NextGame,H::Me,S::Plain},
    {"OnlineOwn","","My own save","Online you go on with your own co-op story. Without one your ordinary save is copied first; the ordinary one is not changed.",W::NextGame,H::Me,S::Plain},
    {"WayMatches","play_as","Jobs and matches","F11 opens on what is being played now, else on everything there is. You are asked along when somebody starts something.",W::NextGame,H::Me,S::Plain},
    {"WayDeliver","","Deliver in peace","F11 opens on the deliveries. Nobody asks you along; what others want to play still stands under Right now.",W::NextGame,H::Me,S::Plain},
    {"WayPeople","","Meet people","F11 opens on who is here, and takes you to them.",W::NextGame,H::Me,S::Plain},
    {"WayBuild","","Build","The first thing the game shows you is the key that opens Strandbox, where you build jobs of your own.",W::NextGame,H::Me,S::Plain},
    {"PubOther","","Choose another server from a list","Shows servers other people run, from a list whose address you enter, with how quickly each one answers.",W::Now,H::Me,S::InDevelopment},
    {"","choice","Last mode","Remembers whether you last chose to host, join, play solo or use a public server, so the launcher opens on it.",W::NextStart,H::Me,S::Plain},
    {"Paste","","Group invite","Where to join. Paste the group invite your friend sent you, or their OpenStrand link. Join starts your game on their server.",W::Click,H::Me,S::Plain},
    {"Primary","","Main button","Does what the chosen mode says: hosts a group server and plays, joins a friend's group, starts solo play or joins the selected public server.",W::Click,H::Me,S::Plain},
    {"PubAddr","directory","List address","The address of the list of public servers. No list is built in: paste the address of one you trust. Only the request for the list is sent.",W::Now,H::Me,S::InDevelopment},
    {"PubRefresh","","Refresh","Asks the list for its servers again and measures how quickly each one answers.",W::Click,H::Me,S::InDevelopment},
    {"PubRegion","","Region","Shows only the servers of one region. The best-server button chooses among them.",W::Now,H::Me,S::InDevelopment},
    {"PubQuick","","Join the best server","Asks the list for the least busy server of your region and joins it.",W::Click,H::Me,S::InDevelopment},
    {"PubRows","","Public servers","The servers of the list, with their players and how quickly they answered. Select one and use the main button.",W::Click,H::Me,S::InDevelopment},
    {"VoiceMute","","Mute","Stops sending your voice to the others until you click it again. You still hear them.",W::Now,H::Me,S::InDevelopment},
    {"VoiceDeafen","","Deafen","Stops playing the others' voices and your own until you click it again.",W::Now,H::Me,S::InDevelopment},
    {"VoiceStop","","Stop voice","Turns proximity voice off for this game. Choose a voice mode in Settings to use it again.",W::Now,H::Me,S::InDevelopment},
    {"Strand","","My strand on this server","Opens your choices on this group server: what of your builds you share, which of your friends you see and who sees you.",W::Click,H::Me,S::InDevelopment},
    {"Owner","","Server owner","Opens the controls of the server you host: its players, what waits for your review and its rules.",W::Click,H::Host,S::InDevelopment},
    {"Invite","","Invite code","The code friends paste under Join a friend to join you. Anyone who has it can join, so share it only with people you want.",W::Now,H::Host,S::Plain},
    {"Copy","","Copy invite","Copies your invite code so you can send it to your friends.",W::Click,H::Me,S::Plain},
    {"HostShared","host_story","Shared story","This PC runs the group server and everyone plays the same story. A friend who joins starts from your newest save the first time, then continues their own. Your newest save is kept on the server.",W::AsHost,H::Host,S::Plain},
    {"HostOwn","","Each our own story","This PC runs the group server and everyone plays their own story with their own saves. Players who are near each other see each other.",W::AsHost,H::Host,S::Plain},
    {"PlayChange","","Change playthrough","Opens the list of your playthroughs. A playthrough is one story with its own saves. You can switch, start a new one, rename, remove, or undo the last host save.",W::Click,H::Me,S::Plain},
    {"CrashSend","","Send diagnostics (after a crash)","Saves a zip of logs for a bug report on your desktop, with the game's own crash report. Nothing is uploaded. Look inside before you share it. The notice goes away.",W::Click,H::Me,S::Plain},
    {"CrashDismiss","","Dismiss the crash notice","Hides the notice about the last crash of the game. It comes back only after another crash.",W::Click,H::Me,S::Plain},
    {"PtList","","Playthroughs","Your stories, each with its own saves: its kind, the place and play time of its newest save, and when you last played it. Select one to read about it.",W::Click,H::Me,S::Plain},
    {"PtStart","","When you join its server","For a story that belongs to a group server: which save it starts from. A server can decide this for all its players, and then the host decides.",W::NextGame,H::Me,S::Plain},
    {"PtDetail","","About this playthrough","What the selected playthrough is, its newest save, what it starts from on a server, and how many earlier save sets are kept in its history.",W::Click,H::Me,S::Plain},
    {"PtClose","","Close","Closes this window. Everything you did here is already done and saved.",W::Click,H::Me,S::Plain},
    {"PtName","","Name","The name for a new playthrough, or the new name for the selected one. Only you see it.",W::Click,H::Me,S::Plain},
    {"PtNew","","New playthrough","Makes an empty playthrough with the name you typed. Your other playthroughs keep their saves. Use this playthrough then starts a new story in it.",W::Click,H::Me,S::Plain},
    {"PtRename","","Rename","Gives the selected playthrough the name you typed. Its saves are not touched.",W::Click,H::Me,S::Plain},
    {"PtUse","","Use this playthrough","Makes the selected playthrough the one you play. The one you leave keeps its saves, and nothing is deleted. Not while the game runs.",W::Click,H::Me,S::Plain},
    {"PtUndo","","Undo last host save","Puts back the save that the last host save replaced in the selected playthrough. The save that is there now goes to its history.",W::Click,H::Me,S::Plain},
    {"PtRemove","","Remove (to the trash)","Moves the selected playthrough with its saves to the trash folder. Nothing is deleted, and the one you are playing cannot be removed.",W::Click,H::Me,S::Plain},
    // ---- Saves
    {"OpenSaves","","Open co-op save folder","Shows the folder where your co-op saves are kept. Co-op play never writes to your ordinary saves.",W::Click,H::Me,S::Plain},
    {"BackUp","","Back up co-op saves","Copies your co-op saves into a backup folder, so you can go back to them.",W::Click,H::Me,S::Plain},
    {"Import","","Copy my saves into co-op","Copies your ordinary saves into the co-op folder as a starting point. The ordinary saves stay as they are.",W::Click,H::Me,S::New},
    {"TestList","","Test saves","Saves made for testing: a new game, or a game far along. They are used only for co-op play.",W::Click,H::Me,S::Plain},
    {"UseTest","","Use this test save","Puts the selected test save in your co-op folder. The save you had there is kept in a backup folder.",W::Click,H::Me,S::Plain},
    {"GetTest","","Get test saves","Opens the page in your browser where the test saves can be downloaded. Nothing is installed until you choose a save.",W::Click,H::Me,S::Plain},
    // ---- Challenges
    {"ChRecorded","","Recorded routes","The routes you recorded in the game with K, newest first. Select one to give it rules.",W::Click,H::Me,S::InDevelopment},
    {"ChName","","Challenge name","The name other players see for this challenge.",W::Click,H::Me,S::InDevelopment},
    {"ChWidth","","Corridor","How wide the allowed path around the route is, in metres. Leaving it for too long fails the run.",W::Click,H::Me,S::InDevelopment},
    {"ChStart","","Start zone","The size of the circle around the start, in metres. The clock starts when you leave it into the corridor.",W::Click,H::Me,S::InDevelopment},
    {"ChFinish","","Finish zone","The size of the circle around the finish, in metres. Reaching it ends the run.",W::Click,H::Me,S::InDevelopment},
    {"ChGrace","","Grace","How many seconds you may stay outside the corridor before the run fails.",W::Click,H::Me,S::InDevelopment},
    {"ChTime","","Time limit","The minutes a run may take. 0 means no limit.",W::Click,H::Me,S::InDevelopment},
    {"ChCases","","Cases to carry","The fewest cases you must carry during the run. 0 means no rule.",W::Click,H::Me,S::InDevelopment},
    {"ChVehicles","","No vehicles","Forbids bikes, trucks and riding along on another player's vehicle during the run.",W::Click,H::Me,S::InDevelopment},
    {"ChCopy","","Copy string","Copies the challenge as a line of text that you can send to anyone, who can then paste it to run it.",W::Click,H::Me,S::InDevelopment},
    {"ChUse","","Run it next game","Makes this challenge the one your next game runs.",W::NextGame,H::Me,S::InDevelopment},
    {"ChPublish","","Publish on the group server","Puts the challenge on your group server for its players to run, if the server's rules allow it.",W::Click,H::Me,S::InDevelopment},
    {"ChPaste","","Paste a challenge","Where you paste the text of a challenge someone sent you.",W::Click,H::Me,S::InDevelopment},
    {"ChServer","","Server's challenges","The challenges published on your group server. Select one to run it.",W::Click,H::Me,S::InDevelopment},
    {"ChRefresh","","Refresh the server's challenges","Asks your group server for its challenges again.",W::Click,H::Me,S::InDevelopment},
    {"ChRun","","Run this challenge next game","Makes the challenge you pasted or selected the one your next game runs.",W::NextGame,H::Me,S::InDevelopment},
    {"ChClear","","Run no challenge","Your next game runs no challenge.",W::NextGame,H::Me,S::InDevelopment},
    {"ChResults","","Your runs","Your finished runs. A run of a challenge from the server can be sent to its board.",W::Click,H::Me,S::InDevelopment},
    {"ChSend","","Send to server","Sends the selected run to the board of its challenge on the group server.",W::Click,H::Me,S::InDevelopment},
    {"","challenge","Chosen challenge","The challenge your next game runs. It is cleared with Run no challenge.",W::NextGame,H::Me,S::InDevelopment},
    // ---- Jobs
    {"JSort","","Sort jobs","Chooses the order of the job list.",W::Now,H::Me,S::Plain},
    {"JFilter","","Filter jobs","Shows only the jobs of one kind.",W::Now,H::Me,S::Plain},
    {"JRefresh","","Refresh","Asks your server for its jobs again.",W::Click,H::Me,S::Plain},
    {"JList","","Jobs","The jobs on your server. Choose one to see what it is about.",W::Click,H::Me,S::Plain},
    {"JDetails","","Job details","What the selected job does and which rules of your server it needs.",W::Click,H::Me,S::Plain},
    {"JPaste","","Paste a job","Where you paste a job's link or its text.",W::Click,H::Me,S::Plain},
    {"JImport","","Look at it","A link opens the job on the main server. A text shows what the job is about; the server's rules still decide whether it may run.",W::Click,H::Me,S::Plain},
    {"JCopy","","Copy a job","Copies the selected job as a line of text that you can send to anyone.",W::Click,H::Me,S::Plain},
    {"JLike","","Like","Gives the selected job a like.",W::Click,H::Me,S::Plain},
    {"JUnlike","","Unlike","Takes your like back from the selected job.",W::Click,H::Me,S::Plain},
    {"JMode","","How to play it","Chooses how the job is played: together, as a race or as a hostile race where runners may shove each other.",W::Click,H::Me,S::Plain},
    {"JQueue","","Begin my next game with it","Your next game on this server begins with this job, if its rules allow it.",W::NextGame,H::Me,S::Plain},
    {"JClear","","Begin without it","Takes the chosen job away. Your next game starts without it.",W::NextGame,H::Me,S::Plain},
    {"JIdeas","","Ideas for your own","Opens a page with jobs to build in the game, step by step.",W::Click,H::Me,S::Plain},
    {"","queued_job","Queued job","The job your next game on a group server starts. It is cleared once the game has started.",W::NextGame,H::Me,S::Plain},
    {"","queued_job_server","Server of the queued job","The server the queued job was chosen on. The job starts only there.",W::NextGame,H::Me,S::Plain},
    {"","queued_job_mode","Mode of the queued job","How the queued job is played: together, as a race or as a hostile race.",W::NextGame,H::Me,S::InDevelopment},
    {"","queued_job_damage","Damage you opted in to","For a queued hostile race: how hard runners can hurt each other, as the server's rule said when you queued it (stamina only, or full damage). A server that says another asks you again.",W::NextGame,H::Me,S::InDevelopment},
    // ---- Settings
    {"GamePath","game","Game folder","The folder of the game that OpenStrand starts. With Steam it must be the folder Steam has registered; the Epic Games Store copy works from its own folder.",W::NextStart,H::Me,S::Plain},
    {"OthersDrawn","others_drawn","Other players shown","How many of the nearest other players are drawn as full characters, from 0 to 32. More cost frame rate. The rest show on the map.",W::NextGame,H::Me,S::Plain},
    {"Port","port","Game port","The network port a game you host uses, with the next one; a group server you host uses the port 100 higher. Change it only if another program needs the default.",W::NextGame,H::Me,S::Plain},
    {"","group_secret","Group key","A secret number that makes your group's invite the same every time. Do not change it, or your friends need a new invite.",W::AsHost,H::Host,S::Plain},
    {"","defaults_version","Defaults upgraded","Remembers that this launcher turned the new co-op features on once, so it does not do it again. Do not change it.",W::NextGame,H::Me,S::Plain},
    {"","player_id","Player number","A random number the launcher made once so servers can tell players apart. It says nothing about you. Do not change it.",W::NextGame,H::Me,S::Plain},
    {"StepBack","","Back","Back to the first screen. Nothing you set is lost.",W::Now,H::Me,S::Plain},
    {"HostStyleChange","","How you play together","Opens the play styles: what is shared, how cutscenes and orders work, for everyone who joins you.",W::Click,H::Me,S::Plain},
    {"HostWorld","host_world","More to play","Your server has quests for three sides, world events every 20 minutes, homes that stay and a place to meet, for everyone who joins. In the game F11 opens the list. It goes with a shared story as well as with your own. Off: only the story and what you build.",W::AsHost,H::Host,S::New},
    {"HostSteam","steam_join","Friends can join through Steam","For friends who have the game on Steam: nothing to install, no router. The invite then names your Steam account, and while you host, Steam shows you as playing. Steam carries the connection, and it goes from PC to PC where it can.",W::AsHost,H::Host,S::New},
    {"HostPort","","Open my router's port","For friends outside your home, unless you use Tailscale. Your router is asked to let players reach this PC until you close the launcher. The invite then holds your internet address, so send it after you ticked this.",W::AsHost,H::Host,S::InDevelopment},
    {"HostElsewhere","","How friends elsewhere can join","The steps for friends who are not in your home: your router, or Tailscale.",W::Click,H::Me,S::Plain},
    {"SubGame","","Game and launcher","The game folder, how many players you see, voice chat and links.",W::Now,H::Me,S::Plain},
    {"SubGroup","","Playing together","Your play style, your character and what you share with the players near you.",W::Now,H::Me,S::Plain},
    {"SubChallenges","","Challenges","Record a route in the game and race others on it.",W::Now,H::Me,S::InDevelopment},
    {"SubJobs","","Jobs","Jobs other players made on your group server.",W::Now,H::Me,S::InDevelopment},
    {"SubAbout","","About and help","The version, updates, the guide and bug reports.",W::Now,H::Me,S::Plain},
    {"BuildReceived","build_received","Build other players' structures","Builds the structures the server hands your game at once, even where the game's own spacing and area checks would stop them. One may overlap something in your world.",W::NextGame,H::Me,S::Plain},
    {"AdvancedBox","","Show every setting","The same switch as on Group settings. Here it shows the settings few players need: the game port, publishing jobs, the rules of a new world and invite links.",W::Now,H::Me,S::Plain},
    {"PublishJobs","publish_jobs","Publish jobs from Strandbox","Lets your game publish jobs to the group server and report runs. The start fails if the server refuses.",W::NextGame,H::Me,S::InDevelopment},
    {"PortMapBox","port_mapping","Open my router's port","While you host, asks your router to forward the port so friends outside your home can join. The router is asked to close it again when you stop.",W::AsHost,H::Host,S::InDevelopment},
    {"GroupPolicy","group_policy","Rules of a new group world","Which rules a new group world starts with: friends share everything, a solo archive keeps one player, public asks for members and review. A world that exists keeps its rules.",W::AsHost,H::Host,S::Plain},
    {"VoiceMode","voice_mode","Proximity voice","Talk to players near you in the game. Push to talk sends while you hold the key; voice activation sends when you speak. The server must allow it.",W::NextGame,H::Me,S::InDevelopment},
    {"VoicePtt","voice_ptt","Push-to-talk key","The key you hold to talk when the mode is push to talk.",W::NextGame,H::Me,S::InDevelopment},
    {"VoiceVolume","voice_volume","Voice volume","How loud the other players' voices are, in percent.",W::Now,H::Me,S::InDevelopment},
    {"VoiceInput","voice_input","Microphone","The microphone that your voice is taken from.",W::NextGame,H::Me,S::InDevelopment},
    {"VoiceOutput","voice_output","Playback device","The speakers or headset the other players' voices play on.",W::NextGame,H::Me,S::InDevelopment},
    {"Protocol","","Open invite links here","Makes links that start with openstrand:// open in this launcher, for your Windows user only.",W::Click,H::Me,S::Plain},
    // ---- Group settings (new)
    {"StyleStory","","Story with friends","Recommended. Friends who play the story together, with every new co-op feature on: cases of a shared order are one set, cargo is handed over and loaded, finishing early needs agreement, cutscenes are voted on.",W::NextGame,H::Group,S::Plain},
    {"StyleTogether","","Stay together","For a group that does everything side by side: every case is needed and everyone votes. One player who is away holds up the others.",W::NextGame,H::Group,S::New},
    {"StyleOwn","","Own pace","Sets the group settings so that you see each other and play your own stories side by side, nobody waits for anybody and the new co-op features are off.",W::NextGame,H::Me,S::Plain},
    {"StyleReset","","Use the recommended settings","Puts every group setting back to the recommended style. Your keys and distances stay as they are.",W::Click,H::Me,S::Plain},
    {"StyleForAll","style_for_all","Everyone uses my choices","When you host a group server, everyone who joins uses your group settings for that session. Quick chat, gestures, the player list and keys stay theirs. Their saved settings are not changed.",W::AsHost,H::Host,S::Plain},
    {"LanguageBox","language","Language","The language of the launcher and of what is drawn over the game: building, the job finder, matches. Automatic: the launcher takes the one of Windows, the drawing over the game the one your game is set to.",W::Now,H::Me,S::New},
    {"","crash_seen_ms","Crash notice seen","Remembers the time of the newest game crash the launcher told you about, so the notice shows once for each crash.",W::Click,H::Me,S::Plain},
    {"GameServiceBox","game_service","Stay on the game's own online service","For you alone, on Steam: your game signs in to its own online service with your account while you play with friends. The Strandbox, shared cargo and materials and leaderboard entries are off for you then.",W::NextGame,H::Me,S::New},
    {"","service_told","The game's own online service explained","Remembers that the launcher told you once what staying on the game's own online service means.",W::Click,H::Me,S::Plain},
    {"","news_seen","What is new seen","Remembers the version whose news the launcher told you, so it tells you once after an update.",W::Click,H::Me,S::Plain},
    {"","guide_seen","The first guide seen","Remembers that you closed the note about the step-by-step guide on the first page, so it does not come back.",W::Click,H::Me,S::Plain},
    {"","normal_told","The normal game explained","Remembers that the launcher told you once what a start of the normal game is, so it does not ask again.",W::Click,H::Me,S::Plain},
    {"","world_was_set","More to play was turned on","Remembers that this launcher turned on more to play on your server, so that turning it off can take it back.",W::AsHost,H::Host,S::Plain},
    {"","style_was_set","Style set on the server","Remembers that this launcher set the play style of your server, so that turning it off can take it back.",W::AsHost,H::Host,S::Plain},
    {"ShowAllBox","show_all_settings","Show every setting","Shows each group setting with what your present choice means, and on Settings the ones few players need. Off shows only the style.",W::Now,H::Me,S::Plain},
    {"StoryFinish","story_finish","Finish story orders","Finish alone, or meet at your destinations first. The host may have set this.",W::NextGame,H::Group,S::New},
    {"StoryLead","story_lead","Leading story orders","Each player starts and finishes their own story orders, or one player leads each main or sub order and the others leave it to that player and take the result. The host may have set this.",W::NextGame,H::Group,S::New},
    {"StoryEarly","story_early_finish","Finishing early","Handing in a story order with cases missing: as the game allows, only when every friend with the order agrees (hold F10), or only with every case. The host may have set this.",W::NextGame,H::Group,S::New},
    {"","story_dialogs","Questions as dialogs","When a friend asks to finish a story order early, the question opens as a dialog of the game's own (Agree, Decline, Later); your own question shows who agreed, with a way to withdraw it. Needs Finishing early to ask.",W::NextGame,H::Me,S::New},
    {"CutsceneSkip","cutscene_skip","Skipping cutscenes","Players in the same cutscene vote to skip it, or each skips alone. Holding F10 for 3 seconds always skips it for you alone. The host may have set this.",W::NextGame,H::Group,S::New},
    {"CutsceneWatch","cutscene_watch","Watching a friend's cutscene","A friend's cutscene starts for you and moves you there: never, near (120 m) or anywhere. Automatic is near in a shared story, never in your own. Private rooms and short cutscenes never move you. The host may have set this.",W::NextGame,H::Group,S::New},
    {"","cutscene_watch_metres","Distance of near","How many metres from a friend's cutscene you still count as near, from 0 (no limit) to 100000. The default is 120.",W::NextGame,H::Group,S::New},
    {"","cutscene_short_seconds","Shortest cutscene that moves you","Cutscenes shorter than this many seconds, from 0 (any length) to 600, never move you; they may still start where you are. The default is 15.",W::NextGame,H::Group,S::New},
    {"CutsceneVote","cutscene_vote_seconds","Waiting for votes","How many seconds, from 10 to 120, you wait for the others to vote before you can skip alone. Does nothing while everyone skips alone.",W::NextGame,H::Group,S::New},
    {"CutsceneWindow","cutscene_window_seconds","Players in a cutscene together","How many seconds apart, from 10 to 600, players can enter the same cutscene and still vote together. Does nothing while everyone skips alone.",W::NextGame,H::Group,S::New},
    {"QuickChatBox","quick_chat","Quick chat wheel","Hold X in the game to pick one of eight fixed lines to say to the group. Needs text chat on the server.",W::NextGame,H::Me,S::New},
    {"Spectate","spectate","Watch other players' deliveries","Watch a player near you make a delivery through their view, from the player list (hold O). Needs Player list and other players shown.",W::NextGame,H::Me,S::New},
    {"StoryBosses","group_bosses","Story bosses together","Players near each other fight a story boss together, with one health bar for all of them.",W::NextGame,H::Group,S::New},
    {"FightsBox","group_fights","Fights together","A fight with catchers in your game is offered to the players near you, who may join as visitors, and your game joins the fights they offer.",W::NextGame,H::Group,S::New},
    {"EnemyAuth","group_enemy_authority","MULEs and BTs react to every Sam","The MULEs and Homo Demens of a camp go for the player they would fight, in whichever game, and hits count for everyone. BTs go for whoever they hear, and you see it. Needs the server to share enemies and other players shown.",W::NextGame,H::Group,S::New},
    {"BodyDetail","body_detail_metres","Simple characters beyond","Beyond this distance, in metres, other players' characters cast no shadow and have no cloth. 0 never simplifies. This saves frame rate.",W::NextGame,H::Me,S::Plain},
    {"BodyHide","body_hide_metres","Hidden characters beyond","Beyond this distance, in metres, other players' characters are hidden and shown as markers. 0 never hides. This saves frame rate.",W::NextGame,H::Me,S::Plain},
    // ---- Group settings: the built features that had no control (owner, 2026-12-01: every built option is shown; only
    // an unfinished feature is labelled, and the label says what is missing)
    {"GroupPullFree","group_pull_free","Help a caught player struggle free","Press N next to a player caught by a BT to help them struggle free. Needs other players shown.",W::NextGame,H::Group,S::New},
    {"GroupCarry","group_carry","Carry a player who is down","Press H next to a player who is down or caught to carry them, and again to set them down. Needs other players shown. H is also the hand-over key: it carries while a player near you is down or caught, and hands over otherwise.",W::NextGame,H::Group,S::New},
    {"GroupLoad","group_load","Load cargo onto a friend's vehicle","Press the hand-over key next to another player's truck, bike or carrier to load the cargo you hold onto it. Needs other players shown and a server that keeps the cases.",W::NextGame,H::Group,S::New},
    {"GroupSignals","group_signals","Signals of players near","Players near you who are down, caught or calling are told to you by name, with their blood and stamina. Needs other players shown.",W::NextGame,H::Group,S::New},
    {"GroupShout","group_shout","Shouts","A call from a player within 80 m is voiced on their body. Needs Signals of players near.",W::NextGame,H::Group,S::New},
    {"GroupRescue","group_rescue","Blood for a player who is down","Press N next to a player who is down or caught to give them blood. Needs other players shown.",W::NextGame,H::Group,S::New},
    {"LostCargoNotices","lost_cargo_notices","Lost cargo notices","You are told when another player delivers cargo you lost. Needs the server's notice key, which a current server gives.",W::NextGame,H::Group,S::New},
    {"GroupMaterials","group_materials","Materials and repairs together","The materials and repairs of a shared structure follow the structure, whoever pays. Needs a group server that shares structures.",W::NextGame,H::Group,S::New},
    {"GroupSigns","group_signs","Signs at once","Signs other players put up stand in your game within seconds. Needs a group server that shares structures.",W::NextGame,H::Group,S::New},
    {"StoryPanel","story_panel","Story orders on screen","A strip under the order tracker says what a shared story order waits for. Hold F4 for the group panel: every case and who has it, the players, the rules, open questions. Group play only.",W::NextGame,H::Group,S::New},
    {"CaseMarkers","case_markers","Story cases on the map","The cases of your shared story orders show where they lie on the ground, and the map marks each one. A friend carrying one is marked on their own marker. Group play only.",W::NextGame,H::Group,S::New},
    {"StatusScreen","status_screen","Mod status screen","Press F5 in the game to see what OpenStrand is doing: the server, the features that run, and the ones that do not work and why. A short message also says when a feature stops working. Needs nothing else; works in every mode.",W::NextGame,H::Me,S::New},
    {"OverlayBox","overlay","Drawing over the game","The card on the title screen, the scoreboard of a match, the job finder and building from the air are drawn over the game's picture. Turn it off if the picture flickers or the game stops at the start. Needs nothing else; works in every mode.",W::NextGame,H::Me,S::New},
    {"GroupMenuBox","group_menu","Group menu","Tap F4 in the game: what waits for you, what you have and who has your things, what happened, and what can be taken back. Held, F4 shows the group panel. Needs Drawing over the game. Off: F4 only shows the panel.",W::NextGame,H::Me,S::New},
    {"GroupMenuNews","group_menu_news","What happened while I was away","When you come back, a card says once what your friends did with your cargo and how far the story got. Needs Group menu. Off: only the menu has it.",W::NextGame,H::Me,S::New},
    {"RuinedCargo","replace_ruined_cargo","Ruined story packages can be replaced","When a package of a main order is ruined, the order goes on. Open any terminal and you get a new one, also for one you left behind. Bombs, people you carry and voidouts still end the order. Needs nothing else; works in every mode.",W::NextGame,H::Me,S::New},
    {"PeopleOnWay","people_on_way","People on the way","Porters and preppers walk the roads of a server, on paths that players walked. Your own way on foot is sent for it, without your name. Off: you meet none, and nothing of where you walk is sent. Needs a server that has them.",W::NextGame,H::Me,S::New},
    {"KeepOwnLook","keep_own_look","Keep my own look in the host's save","Your own glasses, cap, suit colour and worn hats are put back after the host's save loads, and a change at a locker is remembered. Hats the save lacks are not put on. Needs nothing else; works in every mode.",W::NextGame,H::Me,S::New},
    {"StoryCatchUp","story_catch_up","Tell me when the group is further on","When others finished orders while you were away, the launcher asks at the start whether you go on from there. Your own save is kept and can be put back. Needs a server that keeps the group's story save.",W::NextGame,H::Me,S::New},
    {"StoryOffer","story_offer","Offer my story to the group","After an order you finished, your save goes to the group's server, so whoever was away can go on from it. It holds your account number. Off: your saves stay on this PC. Needs a server that keeps the group's story save.",W::NextGame,H::Me,S::New},
    {"SkipBtCamera","skip_bt_camera","No camera swing at BTs","When BTs are near, the picture stays where you look; the scanner still points at them. It turns on the game's own option for it. For players who know the game. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"HideTips","hide_tips","No tip cards","The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links. It sets the game's own option for them. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"SkipResults","skip_results","Pages after a delivery go by themselves","The score, the likes and the grade after a delivery run through without a key. You still get all of it. For players who know the game. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"SkipLoadingWait","skip_loading_wait","Loading screens close by themselves","A loading screen that is done goes away without a key. For players who do not read the tips. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"SkipKnownScenes","skip_known_scenes","Skip scenes the game repeats","Scenes the game shows again and again, as handing in an order, the private room and the lift, are skipped by themselves; new ones play. In a group with a vote it votes for you. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"SkipAllScenes","skip_all_scenes","Skip every cutscene","Every cutscene that can be skipped is skipped by itself, the story too. In a group with a vote it votes for you. For players who have seen it all. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"FewCargoLabels","few_cargo_labels","Fewer labels on loaded cargo","On your vehicles and carriers one package of each kind keeps its name and light, the rest have none. Cargo on the ground is marked as before. For players who know the game. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"NoCargoLabels","no_cargo_labels","No labels on loaded cargo","Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before, and so is the vehicle. For players who know the game. Needs nothing else; works in every mode and alone.",W::NextGame,H::Me,S::New},
    {"MyCharacter","my_character","My character","Others see you as this character, and with See myself as my character on, so do you. A few characters that draw nothing outside their cutscene are not offered, and a server may allow only some. Sam, Fragile and Cliff (naked) are naked on purpose.",W::NextGame,H::Me,S::New},
    {"SuitColor","suit_color","Colour of Sam's suit","All 17 colours of the private room, also those you have not earned yet. Your friends see it too. The group menu changes it while you play. A colour you then pick in the private room stays. A character other than Sam keeps its own clothes.",W::NextGame,H::Me,S::New},
    {"TakeGear","story_take_gear","My gear when I go on from another save","When another player's save takes the place of yours: keep your own gear and lockers, get both, or play with what that save has. Nothing is lost: what you do not play with is kept, and F9 in the game gives it to you.",W::NextGame,H::Me,S::New},
    {"JoinerCargo","joiner_cargo","Host's cargo in my game","First join of a shared story: your game holds a copy of the host's loose cargo. Ask shows a question in the game; the other choices answer it for you. Put aside items are kept safe (F9 gives them back).",W::NextGame,H::Me,S::New},
    {"ShowCharacters","show_characters","Show other players as their characters","See the other players as the characters they chose. A player may pick a naked body on purpose (Sam, Fragile or Cliff, as in their cutscenes): that is not a fault. Off draws everyone as Sam, which is easier on a weak PC.",W::NextGame,H::Me,S::New},
    {"SelfCharacter","self_character","See myself as my character","See yourself as the character you picked, not only the others. You are Sam again in the private room, while your clothes change, in loads and cutscenes. Off keeps your own Sam.",W::NextGame,H::Me,S::New},
    {"GestureBox","gestures","Gestures","Keys 1 to 5 on the number pad make your character gesture, and the players near you see it. Group play only.",W::NextGame,H::Me,S::New},
    {"GroupRoster","group_roster","Player list","Hold O to list the players on the server with distance and state. [ and ] mark one and show where they are; the camera does not follow them. Needs other players shown.",W::NextGame,H::Me,S::New},
    {"GroupScan","group_scan","Share Odradek scans","When you scan, the players near you are told what it found, as a message and marks. Needs other players shown.",W::NextGame,H::Group,S::Unfinished,"the game's own scan reveal is not shown for another player's scan"},
    {"GroupMarkers","group_markers","Share map pins","The pins you put on your map show on the other players' maps with your name, and theirs on yours. The server's map rule must allow it.",W::NextGame,H::Group,S::New},
    {"RiderPose","rider_pose","Seated riders","A player who rides along on a truck or bike (J) sits in the seat and is set down beside it, instead of standing on it. Needs other players shown.",W::NextGame,H::Me,S::New},
    {"VehiclePush","vehicle_push","Solid vehicles","Other players' vehicles are solid: you cannot walk through them, and your own vehicle is moved out of theirs. Needs other players shown.",W::NextGame,H::Me,S::New},
    {"ParkedVehicles","parked_vehicles","Vehicles left for the others","A truck or bike you leave for 3 seconds is offered to the other players. The first to get in takes it. The server's cargo rule must allow it.",W::NextGame,H::Group,S::New},
    {"GroupVoidouts","group_voidouts","Share voidout craters","A crater left by a voidout appears in the other players' games at the same place. Needs a group server that shares enemies.",W::NextGame,H::Group,S::New},
    {"GroupFootpaths","group_footpaths","Footpaths walked together","Paths other players walked are asked for and handed to your game, the most walked first. The server's footpath rule must allow it.",W::NextGame,H::Group,S::New},
    {"GroupWear","group_wear","Timefall wear in step","A shared structure wears the same in every game: yours follows the builder's. Needs a group server that shares structures.",W::NextGame,H::Group,S::New},
    {"GroupZiplines","group_ziplines","Ziplines across players","The ziplines other players built join your network: broken links are repaired and levels are shared. Needs Build other players' structures in Settings.",W::NextGame,H::Group,S::New},
    {"GroupBoard","group_board","Shared delivery board","Press P, then Next page, to see the other players' active orders with destination and cargo. The server's board rule must allow it.",W::NextGame,H::Group,S::New},
    {"GroupReplays","group_replays","Boss Battle replays together","A Boss Battle replay you start also starts in the private rooms of players who chose this, and you fight one boss. Needs a group server that shares enemies, and Story bosses together for one shared boss.",W::NextGame,H::Group,S::InDevelopment},
    {"RouteKey","route_record_key","Key to record a route","The key that records a route in the game and starts a challenge at its start. K is the default. F2, J, F9 and the hand-over key cannot be used, and a key the mod already uses is warned about.",W::NextGame,H::Me,S::Plain},
    {"BoardKey","job_board_key","Key for the job board","A key that opens the job board in the game, besides the menu on F7. Off keeps F7 only. Needs jobs: queue one or turn on Publish jobs from Strandbox.",W::NextGame,H::Me,S::InDevelopment},
    {"HandoverKey","handover_key","Key to hand cargo over","The key that hands your cargo to the player next to you, takes what they offer and loads cargo onto a friend's vehicle. H is the default; it also carries a player who is down or caught, otherwise it hands over. J, F9 and the route key cannot be used.",W::NextGame,H::Me,S::New},
    {"HostileKey","hostile_key","Key to shove in a hostile race","A key that shoves a nearby runner in a hostile race. Off leaves only the job's own shove. Needs a job queued as hostile.",W::NextGame,H::Me,S::InDevelopment},
    {"StrandboxKey","strandbox_key","Key for Strandbox","A key that opens Strandbox, the job editor, in the game, besides the menu on F7. F6 is the default. Off keeps F7 only. Needs Publish jobs from Strandbox in Settings.",W::NextGame,H::Me,S::InDevelopment},
    // ---- About
    {"Guide","","How to play with friends","Shows step by step how to play with friends, for the one who hosts and the ones who join. F1 does the same.",W::Click,H::Me,S::Plain},
    {"FirstTime","","First time here?","Shows step by step how to play with friends, for the one who hosts and the ones who join.",W::Click,H::Me,S::Plain},
    {"Discord","","Ask on Discord","Opens our Discord in your browser: ask when something does not work, or look for people to play with.",W::Click,H::Me,S::Plain},
    {"Home","","Project and issue tracker","Opens the OpenStrand page in your browser, where you can report a problem.",W::Click,H::Me,S::Plain},
    {"Diagnose","","Send diagnostics","Saves a zip of logs for a bug report on your desktop. Nothing is uploaded. Look inside before you share it.",W::Click,H::Me,S::Plain},
    {"Remove","","Remove OpenStrand","Takes OpenStrand out of the game folder. Your co-op saves and settings stay.",W::Click,H::Me,S::Plain},
    {"UpdateCheck","","Check for updates","Asks the release page whether a newer version exists. Nothing about you is sent.",W::Click,H::Me,S::InDevelopment},
    {"UpdateInstall","","Download and install","Downloads the newer version, checks it and installs it.",W::Click,H::Me,S::InDevelopment},
    {"WhatsNew","","What is new","Shows what this version brought.",W::Click,H::Me,S::Plain},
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
            if(!std::strcmp(o.control,"Paste"))o.what="";
#endif
#ifdef MUTANT_OPTIONS_JARGON
            if(!std::strcmp(o.control,"Port"))o.what="The network port (udp_port) a game you host uses.";
#endif
#ifdef MUTANT_OPTIONS_LONG
            if(!std::strcmp(o.control,"Name"))o.what="The name the other players see with your character, in every game you start from this launcher, on every server that you join, including servers that you have never heard of and servers that other people run for their friends, and the name stays until you change it again here or in the settings file of the launcher.";
#endif
#ifdef MUTANT_OPTIONS_MISSING_INI
            if(!std::strcmp(o.ini,"port_mapping"))o.ini="port_mapped";
#endif
#ifdef MUTANT_OPTIONS_MISSING_CONTROL
            if(!std::strcmp(o.control,"StoryFinish"))o.control="StoryFinishBox";
#endif
#ifdef MUTANT_OPTIONS_NEW_PLAIN
            if(!std::strcmp(o.control,"GroupRescue"))o.status=Status::Plain;
#endif
#ifdef MUTANT_OPTIONS_SHARED_NEW
            if(!std::strcmp(o.control,"HostShared"))o.status=Status::New;
#endif
#ifdef MUTANT_OPTIONS_SCAN_NO_MISSING
            if(!std::strcmp(o.control,"GroupScan"))o.missing="";
#endif
#ifdef MUTANT_OPTIONS_TRIED_WORDS
            if(!std::strcmp(o.control,"Spectate"))o.what="Lets you watch a player near you make a delivery. Not yet tried in a real game.";
#endif
#ifdef MUTANT_OPTIONS_BADGE_WORDS
            if(!std::strcmp(o.control,"GroupSigns"))o.what="Signs other players put up stand in your game within seconds. Needs a group server that shares structures. Not yet tried.";
#endif
#ifdef MUTANT_OPTIONS_STORY_NEEDS
            if(!std::strcmp(o.control,"StoryFinish"))o.what="Finish alone, meet at your destinations first, or let the story host hand in.";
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
#ifdef MUTANT_OPTIONS_FINISH_HOST
            if(!std::strcmp(o.control,"StoryFinish"))o.what="Finish alone, meet at your destinations first, or let the story host hand in and be offered their save at your next start. The host may have set this.";
#endif
#ifdef MUTANT_OPTIONS_STORY_HOST
            if(!std::strcmp(o.control,"StoryEarly"))o.what="Handing in a story order with cases missing.";
#endif
#ifdef MUTANT_OPTIONS_STORY_STATUS
            if(!std::strcmp(o.control,"StoryEarly")){o.status=Status::Unfinished;o.missing="the story finish is not wired in the mod yet";}
#endif
#ifdef MUTANT_OPTIONS_STORY_WHO
            if(!std::strcmp(o.control,"StoryEarly"))o.who=Who::Me;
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

std::string badge(const Option& o){
    switch(o.status){
    case Status::New:return "New \xe2\x80\x94 please test";
    case Status::InDevelopment:return "In development \xe2\x80\x94 not ready for testing";
    case Status::Unfinished:return "Unfinished";
    case Status::Plain:break;
    }
    return {};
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
    if(o.status!=Status::Plain&&o.status!=Status::Unfinished)s="["+badge(o)+"] "+s;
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
