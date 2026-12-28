#pragma once
// The players' own server for the game's online layer (the shared world: structures, signs, likes, lost cargo).
// Game-free core: sign-in and one gateway call at a time on JSON values; `http.cpp` puts it on a socket. The
// message shapes are the game's own (mod/game_offsets.md, "Online protocol"); nothing here talks to the publisher's
// service or knows its keys. One World is one co-op group's shared world and is saved as one JSON document.
#include "dirty.h"
#include "fast_timers.h"
#include "limits.h"
#include "handover.h"
#include "reports.h"
#include "../common/quicklines.h"
#include "cases.h"
#include "journal.h"
#include "footpaths.h"
#include "identity.h"
#include "../common/porterlevel.h"
#include "stats.h"
#include "colours.h"
#include "../common/json.h"
#include "../common/hash.h"
#include "lostcargo.h"
#include "wasted.h"
#include "lockers.h"
#include "contracts.h"
#include "profiles.h"
#include "rankings.h"
#include "pins.h"
#include "link_events.h"
#include "together.h"
#include "storyfacts.h"
#include "orderdone.h"
#include "clearedareas.h"
#include "orderflags.h"
#include "board.h"
#include "cutscenevote.h"
#include <array>
#include <cstdint>
#include <deque>
#include <stdexcept>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <string>
#include <tuple>
#include <vector>
namespace world {
constexpr int VersionMajor=0,VersionMinor=12;      // what this game build requires of getVersion
constexpr size_t MaxObjectsPerPlayer=4000,MaxAccounts=65536,MaxNameBytes=64,MaxKeyBytes=96,MaxLikes=2000;
// MaxAccounts: the most accounts one world keeps, every player who ever joined it (the policy's `players` is at most
// this). How many play at once is the relay's limit (RelayPlayersMax, 1024).
// Linked servers (README, "Linked servers"): at most this many objects held from one other server, this many bytes
// for one object's data on the way, and this much for one page and one request of a live link.
constexpr size_t MaxImportedPerServer=20000,MaxSharedPostBytes=64*1024,LinkPageObjects=500,LinkPageBytes=1024*1024,MaxLinkRequestBytes=4096;
constexpr size_t MaxWorldFileBytes=512u*1024*1024;
// What one game may send (a stranger's client can send anything): a gateway call's body (a footpath's data is the
// largest the game sends, footpaths::MaxDataChars), one stored object's data (the same as a linked object's), and the
// ids one getQpidObjects, lookup or reverseLookup is answered for (the game asks at most 10 in a refresh; reverseLookup
// carries a Steam friend list). Further ids are not answered.
constexpr size_t MaxGatewayBodyBytes=512*1024,MaxObjectPostBytes=MaxSharedPostBytes,MaxRefreshIds=64,MaxLookupIds=512,MaxReverseLookupIds=2048;
// A world whose last save came to this much takes no new objects until it is smaller again: the save after them would
// not load (MaxWorldFileBytes).
constexpr size_t FullWorldFileBytes=MaxWorldFileBytes/4*3;
// Identity keys (README, "Identity"): how long a sign-in ticket and a relay token are good. A ticket: until its first
// sign-in, at most TicketUnusedSeconds after it was made; then TicketGraceSeconds more (a sign-in that is asked again), and
// for as long as its player's game is in touch: his relay or notice token was used in the last TicketTouchSeconds. A game
// signs in again when it was back at its title screen or lost the connection.
// A relay token: until its first HELLO, at most RelayTokenUnusedSeconds; then while HELLOs keep coming, until
// RelayTokenIdleSeconds after the last one. A new one of either kind ends the player's older one.
// PassSleepSeconds: how long a game may say nothing and still go on with its passes. A PC or a handheld in standby, a home whose
// connection is out, a host who comes back in the evening: the game itself cannot ask for new passes (only the launcher signs),
// so what ends sooner leaves its player without map, orders and friends until the game is started again.
constexpr int64_t PassSleepSeconds=12*3600;
constexpr int64_t TicketUnusedSeconds=1800,TicketGraceSeconds=120,TicketTouchSeconds=PassSleepSeconds,RelayTokenUnusedSeconds=1800,RelayTokenIdleSeconds=PassSleepSeconds;
// A notice token (README, "What the game is told"): the mod's read of its player's own objects' states, under every
// identity. Good until its first read, at most NoticeTokenUnusedSeconds; then while reads keep coming, until
// NoticeTokenIdleSeconds after the last. The time of the last read is saved at most every NoticeTokenSaveSeconds, so a
// token outlives a short restart of the server. A new one ends the player's older one.
constexpr size_t ChatKept=200,ChatBatch=50,ChatMaxChars=160,ChatMaxBytes=640,ChatPerWindow=5;constexpr int64_t ChatWindowSeconds=10;
constexpr int64_t NoticeTokenUnusedSeconds=1800,NoticeTokenIdleSeconds=PassSleepSeconds,NoticeTokenSaveSeconds=300;
constexpr int64_t DashboardTokenIdleSeconds=900;   // the owner's page in a browser: it asks for a new one itself
constexpr size_t PassBytes=32;                      // a ticket or relay token: at most this many letters and digits
// Who a player sees (README, "How many players one player sees"): at most MaxFriends on his friend list, and a cap of
// at most MaxNearCap players near him shown at once (the relay's own limit of players).
constexpr size_t MaxFriends=256;constexpr int64_t MaxNearCap=1024;
// Roads paved together (README, "Roads paved together"): what each player put into the game's auto-pavers, by the
// paver's construction id (the same in every game, 1..MaxPaverId) and resource (0..HighwayResources-1). One call holds
// at most MaxHighwayEntries entries, one entry 1..MaxHighwayAmount; a player keeps at most MaxHighwayKeys pairs of
// paver and resource, each total at most MaxHighwayTotal (more is not counted). Likes for them: at most MaxHighwayAmount
// in one entry.
constexpr size_t MaxHighwayEntries=64,MaxHighwayKeys=1024;
constexpr int64_t MaxPaverId=999999,HighwayResources=6,MaxHighwayAmount=100000,MaxHighwayTotal=1000000000;
struct Reply { int status=200;std::string body="{}";std::string contentType="application/json"; };
// A launcher's call refused with this status and reason (the collection calls: 400, 403 or 409).
struct Refused : std::runtime_error { int status;Refused(int s,const std::string& why):std::runtime_error(why),status(s){} };
// Collections (../docs/COLLECTIONS.md): where a player's game last was, as the relay heard it (World::noteSpot). Game
// axes in metres (x, y on the ground, z up); `yaw` the porter's facing in radians (0: +y, pi/2: +x), when known.
struct PorterFacts { uint64_t id=0;std::string name;bool here=false;porterlevel::Deeds deeds{}; };   // id: his number on the relay; here: his game told its place in the last minute
struct Spot { double x=0,y=0,z=0;bool haveYaw=false;double yaw=0;int64_t at=0;std::string name;uint32_t area=0; };
constexpr size_t MaxSpots=1024;
constexpr int64_t ChatWaitMinMs=2000,ChatWaitMaxMs=10000;   // how often a game reads the chat: every 2 s, up to 10 s in a crowd
constexpr int64_t MapFreshSeconds=5,MapWaitMinMs=2000,MapWaitMaxMs=30000;constexpr size_t MapPlayersMax=128,WorldIdsWaitMs=60000;
// What other players built, read by each game while it plays (built): how often, how many ids of removed objects are
// remembered (an older version reads everything again), and how many objects one full read lists.
constexpr int64_t BuiltWaitMs=3000;constexpr size_t BuiltGoneMax=4096,BuiltFullMax=2000;constexpr size_t BuiltSayMax=64;   // builtSay: at most so many objects, and so many gone, in one call
bool gameIdText(const std::string& id,const std::string& type);   // an id as the game knows it: the type letter and 12 letters or digits
inline const std::string BuiltKinds="pcswbnrlgjza";   // what built lists: the kinds the game's construction manager makes
constexpr int64_t SignsWaitMs=3000;constexpr size_t SignsFullMax=1000;   // signs (signs): how often, how many one full read lists
constexpr int64_t GazerLifeBit=int64_t(1)<<52;   // in the key of a `bosslife`: a gazer's life, not a boss part's (mod/bts.h HpKeyBit)
constexpr int64_t EventWaitMs=2000,EventKeepSeconds=3600,LevelKeepSeconds=30*24*3600,RainKeepSeconds=60,ReplayKeepSeconds=300;constexpr size_t EventsMax=20000;   // world events (eventSay, eventRead)
// Orders taken together (README, "Orders taken together"): kinds `order` and `unit` are kept per party (a run of one
// order that its leader started), a day; a party is a number 1..MaxParty; `place` and `data` hold at most 3 numbers.
// Parties above 2^52 are reserved (storycases.h): the story announcements use a player's own number as the party.
constexpr int64_t OrderKeepSeconds=24*3600,MaxParty=(int64_t(1)<<53)-1;constexpr size_t EventDataMax=3;
// Materials and repairs on shared structures (README, "Materials and repairs on shared structures"): kind `supply`, one
// entry per structure (key) and player (party: supplyParty of his id), data six material and six repair counts.
constexpr int64_t SupplyKeepSeconds=180*24*3600,SupplyCountMost=1000000;constexpr size_t SupplyCounts=12,SupplyPerPlayer=2000;
int64_t supplyParty(const std::string& playerId);   // 1..2^52: the same number for every structure he supplies
// Timefall wear kept in step (README "Timefall wear kept in step"): kind `wear`, one entry per structure (key) and player
// (party: supplyParty), data the durability his game reads and 1 when he built it (0 otherwise). An entry is fresh for
// WearFreshSeconds after it was last said, kept WearKeepSeconds; a player says at most WearPerPlayer structures at once.
constexpr int64_t WearFreshSeconds=60,WearKeepSeconds=120;constexpr size_t WearPerPlayer=256;constexpr double WearMost=10000000;
// Mission event timers kept in step (README "Order timers kept in step"): kind `timer`, one entry per timer (key: mission << 20 |
// timer id) and player (party: supplyParty), the state plus one in value, data the timer id, limit, elapsed (seconds) and display.
// Said again every second while it runs: kept TimerKeepSeconds; a player keeps TimerPerPlayer entries and says TimerBurst in
// TimerSayWindowSeconds.
constexpr int64_t TimerKeepSeconds=30,TimerSayWindowSeconds=10,TimerIdMost=(int64_t(1)<<20)-1;constexpr size_t TimerPerPlayer=16,TimerBurst=60;constexpr double TimerMost=10000000;
// Story cutscene plans (mod/cutfollow.h): kind `cutplan`, one entry per cutscene row (key: a 52-bit hash of its play fact) and
// player (party), the state in value (1 idle start, 2 play fact, 3 ended), data the area and the place; said again every 5 s
// while the leader's cutscene runs, kept CutPlanKeepSeconds. The story event stream (mod/missionsteps.h): kind `step`, one
// entry per mission message (key: mission << 32 | message hash) and player, kept StepKeepSeconds, record only.
constexpr int64_t CutPlanKeepSeconds=30,CutPlanWindowSeconds=10,StepKeepSeconds=600,StepWindowSeconds=10;constexpr size_t CutPlanPerPlayer=8,CutPlanBurst=20,StepPerPlayer=256,StepBurst=100;constexpr double CutPlanMost=1000000;
constexpr int64_t FootpathWaitMs=10000;   // how often a mod reads footpathRead
// Vehicles left for the others (vehicleRead, vehicleSay): how often to read, how many a world and one player keep, how long.
constexpr int64_t VehicleWaitMs=3000,VehicleKeepSeconds=7*24*3600;constexpr size_t VehiclesMax=1000,VehiclesPerPlayer=4,VehicleGoneMax=4096;
constexpr int64_t SpotFreshSeconds=600,MaxNearMetres=2000,AreaSearchMetres=1500;
// What may travel between two servers. Text form: "all", "none", or terms separated by ';':
//   types=l,rope,e   owners=NAME,zygo_...   areas=226,227   max-age=30d (s, m, h, d)   likes=no   imported=yes
// A term that is left out does not narrow. `imported=yes` also passes objects that are themselves imports.
struct Filter {
    bool none=false;
    std::set<std::string> types,owners;std::set<int64_t> areas;
    int64_t maxAgeSeconds=-1;
    bool likes=true,imported=false;
};
Filter parseFilter(const std::string& text);        // throws std::runtime_error with the reason
// The names a game shows for a builder (README, "Builder names"). Each world may have a short display name (`--name`):
// 1..MaxHomeChars characters, at most MaxHomeBytes bytes of UTF-8, no control characters, no space at either end.
// `lookup` answers this server's own players with their name only, and the builder of an imported object with
// "Name · Home", Home the display name of the server it was first built on; the whole label is at most MaxLabelChars
// characters and MaxLabelBytes bytes (the game's label holds no more), and only the name part is cut to fit.
constexpr size_t MaxHomeChars=12,MaxHomeBytes=16,MaxLabelChars=24,MaxLabelBytes=32,HomeIdChars=8;
bool serverNameText(const std::string&);
std::string cutText(const std::string&,size_t chars,size_t bytes);   // whole UTF-8 characters, then no space at the end
std::string builderLabel(const std::string& name,const std::string& home);   // "Name · Home"; `home` "": the name only
// One object on its way between servers: `server` and `id` are where it was first built and its id there; `home` that
// server's display name ("" when it has none: the form from before, which the taking side names itself).
struct Shared {
    std::string server,id,creator,name,home;int64_t updated=0,likes=0;json::Value post;
    std::string type() const {return post.get("t").string();}
    int64_t area() const {return post.get("q").integer();}
};
Shared readShared(const json::Value&);              // strict: throws for anything but exactly a well-formed object
json::Value writeShared(const Shared&);
bool passes(const Filter&,const Shared&,bool imported,int64_t nowSeconds);
bool serverIdText(const std::string&);              // 4..32 letters and digits
bool objectIdText(const std::string&);              // 2..64 letters and digits
struct ImportResult { size_t added=0,updated=0,unchanged=0,removed=0,filtered=0,own=0; };
// The server's policy (README, "Server policy"): a preset and single settings, saved with the world. Values:
//   join invite|open (recorded only)   build everyone|members|nobody   accept_offers auto|review|never
//   limit N (objects per player, 0 = none)   withdrawal stay|go   players N (1..MaxAccounts)
//   offer_builds yes|no|ask, offer_old yes|no: what a player who chose nothing has chosen
//   order newest|liked, per_builder N (0 = none), spread METRES (0 = off): which objects a game is handed (curate)
//   identity none|keys: keys refuses every sign-in but a launcher's ticket, and every API call that is not signed
//   near_cap N (0 = none): the most players near one broadcast player he is shown on the relay
//   challenges everyone|members|owner|nobody: who may publish a route challenge (challenges.h)
//   import everyone|members|owner|nobody: who may import a collection (../docs/COLLECTIONS.md); import_cost free|materials
//   (materials: what an imported structure carried is recorded on it; nothing is taken yet)
//   chat on|quick|off: players' text chat on this server (World::chatSay); quick (the public preset): only the ready lines of the quick chat (../common/quicklines.h)
//   world save|server: server: a game shows only what is on this server and hides what its save holds, which stays in
//     the save (public preset); save: a game keeps its save's structures and adds the server's.
//   map on|off: every player here is shown on the others' map (World::mapRead); off in the public preset, where strangers
//   would follow each other across the world
//   free_build off|on: the games here switch off the rules on where a structure may stand (../mod/freebuild.h)
//   lockers on|off: what a player leaves in a facility's shared locker is handed to the others there (lockers.h); off
//   in solo
//   test_mode off|on: every player's co-op mod starts in test mode (unlimited materials, stamina and blood; for alpha
//   testers); the launcher writes it into the game's config, the server itself does nothing with it
//   rankings on|off: the game's own leaderboards (Director's Cut races, the firing range, ranking orders) are this
//   server's: each player ranked among its players (rankings.h); off: the game is told no season is open, as before
//   footpaths everyone|members|nobody: whose walked paths the other players' games are handed (footpaths.h); footpath_days N
//   (0..365, 0 = never): how long a walk stays before it fades
//   contracts on|off: a player's strand contracts (contracts.h) put those builders' objects, locker cases and lost cargo
//   first in what his game is handed; off: they are kept and listed but change no answer
struct Policy {
    int64_t muleRestockMinutes=120; // server minutes before another MULE loot round opens
    int64_t caseAbsentSeconds=600; // carried cases return to ground after this absence; 0 keeps them forever
    int64_t playerRate=20,playerBurst=200,newAccounts=10,accountWindow=86400;
    std::string jobs="everyone",jobActions="boss",jobSaves="off",jobBoard="on",jobFallback="off";
    std::string preset="friends",join="invite",build="everyone",acceptOffers="auto",withdrawal="go",offerBuilds="yes",offerOld="no",order="newest",identity="none",challenges="everyone";
    std::string importWho="everyone",importCost="free",chat="on",map="on",world="save",cargo="on",worldCargo="on",freeBuild="off",enemies="on",stats="everyone";
    std::string rankings="off";  // rankings on|off: the game's leaderboards (races, the firing range, ranking orders) among this server's players (rankings.h)
    std::string lockers="on";   // lockers on|off: what one player leaves in a facility's shared locker is there for the others (lockers.h)
    std::string storyFinish="players",storyCases="players",storyEarlyFinish="players";   // experimental story cargo; players keep their own settings
    // joiner_cargo ask|host|order|merge (joiner_cargo_fallback host|order, joiner_cargo_gear keep|aside, joiner_cargo_timeout_seconds 10..600):
    // what a player's first hello does with the host's cargo copy in their game (docs/design/joiner-cargo.md); the case ledger carries it out
    std::string joinerCargo="ask",joinerCargoFallback="host",joinerCargoGear="keep";int64_t joinerCargoTimeout=120;
    std::string cargoUndo="on";   // cargo_undo on|off: whoever used up, broke or lost a thing can have it back (journal.h); friends only
    std::string storySave="on",groupStory="everyone",storyStart="players"; // Friends trusts its invitees; public and solo keep story saves off
    // play_style players|STYLE[+key=value...]: the host's group choices, used by everyone who joins with the launcher (launcher/advice.h);
    // the server keeps and hands out the text and does nothing else with it
    std::string playStyle="players";
    std::string characters="all";   // characters all|recommended|sam|KEY[,KEY...]: which characters players may appear as (common/characters.h); kept in its canonical text, Sam is always allowed
    std::string cutsceneWatch="players";   // cutscene_watch players|off|near|anywhere: whether the others' cutscenes start in a player's game and bring him along (mod/cutwatch.h)
    std::string storyLead="players";   // story_lead players|each|one: whether one player leads each story order (each: nobody is refused; one: the others leave it to its holder; order gate)
    std::string cutsceneSkip="players";   // cutscene_skip players|each|majority|all|host: how a cutscene is skipped by the players in it (cutscenevote.h)
    std::string together="on";   // deliveries made together (together.h): off in the solo preset
    std::string contracts="on"; // contracts on|off: a player's strand contracts come first in what his game is handed (contracts.h)
#ifndef MUTANT_POLICY_TEST_DEFAULT
    std::string testMode="off";
#else
    std::string testMode="on";
#endif
    std::string dashboard="owner";   // browser access: owner, players or off; positions still obey map
#ifndef MUTANT_POLICY_VOICE_DEFAULT
    std::string voice="off"; // launcher proximity voice; explicitly enabled by the server owner
#else
    std::string voice="on";
#endif
    std::string travel="nobody";
    int64_t travelCases=0,travelCooldown=60;
    std::string board="on";
    int64_t limit=0,players=int64_t(MaxAccounts),perBuilder=0,spread=20,nearCap=32;
#ifndef MUTANT_POLICY_HOSTILE_DEFAULT
    std::string hostile="off";      // hostile on|off: runners of a hostile race may shove each other (relay.h); off in every preset
#else
    std::string hostile="on";
#endif
    int64_t jobEvents=20;           // job_events 0..120: under open_play, every so many minutes the server itself invites everyone to one of its jobs (Jobs::event); 0 never
    int64_t homes=1;                // homes 0..20: so many places of their own a player may put into this world for good (places.h); 0: none, and no hub
    std::string readyWorld="on";    // ready_world on|off: quest lines, events and a place to meet that come with the server (ready_world.h), where open_play is on
    int64_t passers=4;              // passers 0..12: so many people are on the way near each player, on paths players walked (passers.h); 0: nobody, and no path is kept
    std::string powers="jobs";      // powers jobs|on: on: everyone leaps, glides and changes any vehicle into a machine, everywhere outside a run (../docs/design/wild.md); jobs: only what a job gives
    std::string openPlay="off";     // open_play on|off: the launcher turns the job finder, jobs and (who may publish) the Strandbox on for everyone who joins, with no setting of their own
    std::string friendlyFire="off"; // friendly_fire on|off: in a hostile race, friends may shove each other too
#ifndef MUTANT_POLICY_DAMAGE_DEFAULT
    std::string hostileDamage="job";       // hostile_damage job|stamina|full: what the job says (blood only where its players shoot each other, ../docs/design/shootout.md; whoever loads it is told), stamina (no blood, no cargo, whatever a job says) or full (gunfire and hits cost blood in every hostile race)
#else
    std::string hostileDamage="full";
#endif
    int64_t hostileHitCap=100,hostileBudget=450,hostileRoundBlood=0;   // hostile_hit_cap, hostile_budget: under full, the most one hit takes, and all hits together in a second (the game's own life points); hostile_round_blood: the blood each round that hits takes, 0 (default): what its weapon takes (../mod/shothit.h)
    std::string footpaths="everyone";int64_t footpathDays=30;   // footpaths everyone|members|nobody, footpath_days 0..365 (README "Footpaths walked together")
};
Policy presetPolicy(const std::string& name);       // friends, solo or public; throws for anything else
bool validPlayStyle(const std::string&);   // the form only: "players", or story|together|own|everything with +key=value parts, MaxPlayStyle characters
constexpr size_t MaxPlayStyle=380;         // the launcher takes a setting of at most 400 characters
void setPolicy(Policy&,const std::string& keyValue); // "KEY=VALUE"; throws with the reason and leaves it as it was
std::vector<std::pair<std::string,std::string>> policyItems(const Policy&);   // key and value, in a fixed order
std::string heldText(const std::string& why);       // why an object is held (build, member, limit), in words
// Which objects of one area a player's game is handed (README, "Which objects a game is handed"). Pure: the World
// gives it the area's objects, what was handed to that player there before, and the policy.
struct Candidate {
    std::string id,creator,type;int64_t area=0,updated=0,likes=0;
    bool shared=true;                                // handed to every player (not kept, held or waiting)
    // `creator` is the builder the games are told; `owner` the player it belongs to ("": the creator). They differ
    // only for a structure imported from a collection: told as its importer's collection builder, owned by him, and
    // handed to him whatever its state (../docs/COLLECTIONS.md, "Who the games are told built it").
    std::string owner;
    bool placed=false;double x=0,y=0,z=0;           // its position in metres, when it has one
};
struct Curated { std::vector<std::string> handed,remember; };
constexpr size_t MaxPickAreas=128,MaxPicksPerArea=1000;   // what is remembered per player, and per player and area
// `counts`: the number the game asks per kind (nullptr: no number, every kind); `previous`: what was remembered for this
// player and area, most recently handed first; `friends`: the asker's friends; `contracts`: the builders he has a strand
// contract with, whose objects come before everything else (README "Strand contracts"). Returns the answer (`handed`)
// and what to remember for the next one: what was handed, then what was remembered before and is still there.
Curated curate(const std::string& player,int64_t area,const std::map<std::string,int64_t>* counts,const std::vector<Candidate>& candidates,
               const std::vector<std::string>& previous,const Policy& policy,const std::set<std::string>& friends={},
               const std::set<std::string>& contracts={});
std::string typeName(const std::string& letter);    // "ladder" for "l"; the letter itself for a kind without a name
// A gateway request body as the game sends it with plain bodies: {"data":"<json, quotes not escaped>"}, or plain JSON.
std::string unwrap(const std::string& body);
class World {
public:
    explicit World(std::function<std::string()> randomToken={});
    // Sign-in. `key` names the account (a Steam id read from the ticket, or a key in the address); the same key is
    // always the same player. Returns the game's auth response, with a fresh session token and `gateway` as given.
    // Refused (403) under identity keys, and for an account of the key form (identity.h) whatever the policy.
    Reply signIn(const std::string& key,const std::string& displayName,const std::string& gateway,const AccountSource& source={});
    // Identity (README, "Identity"). A sign-in with a ticket the launcher took for its player (apiTicket): that
    // player's session, while the ticket is good.
    Reply signInTicket(const std::string& ticket,const std::string& displayName,const std::string& gateway,int64_t now);
    // For a signed call of the player whose account (identity::account) this is, under identity keys: a sign-in ticket,
    // or a relay token for his relay id. Makes the player when the account is new (the `players` setting applies).
    // Throws std::runtime_error with the reason when refused, and then changed nothing.
    json::Value apiTicket(const std::string& account,int64_t now,const std::string& name={},const AccountSource& source={});   // name: the launcher's name for him
    json::Value apiRelayToken(const std::string& account,uint64_t relayId,int64_t now,const AccountSource& source={});
    // May this HELLO's (or BYE's) token speak for relay id `id`? identity none: the token is the group's key
    // (`groupKey`); keys: a good relay token of that id (a HELLO it admits keeps it good).
    bool relayAdmit(uint64_t id,const std::string& token,const std::string& groupKey,int64_t now);
    // What the game is told (README, "What the game is told"). A notice token for the player of this account (made
    // when new, as by choices; any identity: the API's own rules say who may ask), and the read it allows: the states of
    // his own objects built here and nothing else. `since` is the `version` of his last answer: the objects whose state
    // changed after it, or every one of his objects (`full`) when it is not a version of this process.
    json::Value apiNoticeToken(const std::string& account,int64_t now,const std::string& colour="",uint64_t relayId=0,const AccountSource& source={},const std::string& name="");
    // Separate write credential: never accepted by the gateway, notice reads or owner calls.
    json::Value apiJobToken(const std::string& account,bool publish,int64_t now,const AccountSource& source={});
    // A job token's account; for a job being published also a dashboard token's (dashboardAccount): the job editor of the dashboard.
    std::string jobAccount(const std::string& token,bool publishing,int64_t now);
    std::string dashboardAccount(const std::string& token,int64_t now);
    // Idempotent job rewards in the game's like history (object is the unique run id).
    std::string jobPlayerName(const std::string& account,const AccountSource& source={});
    // Resolve only server-issued credentials; this does not authorize a call or renew a token.
    std::string requestAccount(const std::string& token,const std::string& kind,int64_t now) const;
    bool jobReward(const std::string& account,const std::string& once,const std::string& run,int64_t now);   // false: already given for `once`
    Reply playerColours(const std::string& token,int64_t now);
    // Server totals and top five per stat, gated by a notice token; stats=own hides other players and ranks.
    Reply statsRead(const std::string& token,int64_t now);
    // The game's leaderboards with names (README "Rankings"; rankings.h), gated by a notice token: the boards this
    // player has a score on (`all`: every board), the first ten of each and his own line; names only under stats=everyone.
    Reply rankingsRead(const std::string& token,bool all,int64_t now);
    // One delivery more for that account (something taken along for somebody on the way, passers.cpp); false: nobody of that account is known here.
    bool delivered(const std::string& account);
    // What the porter level is made of besides the jobs (jobs.h Jobs::porters), by account: everybody who is not banned.
    std::map<std::string,PorterFacts> porterFacts(int64_t now) const;
    // TEST-ONLY fast-timers mode (--test-fast-timers, default off; refused/ignored in COOP_RELEASE).
    void setFastTimers(bool on){
#ifdef COOP_RELEASE
        (void)on;fastTimers_=false;
#else
        fastTimers_=on;
#endif
    }
    bool fastTimers() const {return fastTimers_;}
    const Timers& timers() const {return world::timers(fastTimers_);}
    void noteLike(uint64_t from,uint64_t to,uint32_t serial);
    void noteTravel(uint64_t relayId,uint32_t area,const std::array<double,3>& position,uint16_t flags,uint64_t ms,int64_t seconds=0);
    Reply notices(const std::string& token,const std::string& since,int64_t now);
    // Text chat (README, "Text chat"): a game's notice token names the player. chatRead: `on`, `next` (what to ask for next
    // time) and the lines from `since` on, at most ChatBatch; without `since`, none (a game joining sees no history).
    // chatSay {"text":...}: one line under the player's name. Kept in memory only, the last ChatKept lines, and written
    // to the server's event log for its owner. 403 off or no good token, 400 no usable text, 429 too fast.
    Reply boardCall(const std::string& token,const std::string& method,const std::string& body,int64_t now);
    Reply chatRead(const std::string& token,const std::string& since,int64_t now);
    Reply chatSay(const std::string& token,const std::string& body,int64_t now);
    // Somebody or a job reported to the host (reports.h): {"player":RELAY ID,"why":"words|play"} or {"job":ID,"why":"words|broken"}, with the notice
    // token. jobNamed: a job's name and its author's ("" "": none such); asked before this world's lock is taken (jobs.h takes them the other way round).
    Reply reportSay(const std::string& token,const std::string& body,int64_t now);
    std::function<std::pair<std::string,std::string>(const std::string&)> jobNamed;
    json::Value apiReports(int64_t now);bool reportDone(const std::string& id);   // the host's
    // The other players for this player's map (README, "Players on the map"): with a notice token, `on` and, while the policy
    // says on, the players the relay placed in the last MapFreshSeconds: `id`, `name`, x, y, z (game axes), `yaw` and `area` when
    // known; the MapPlayersMax nearest to (x, y) when the game says where it is, only those of its `area` when it says that.
    // `wait_ms`: how long the game should wait before it asks again, longer the more players are placed.
    // Under identity keys his own entry is left out and his choice of who he is shown holds; elsewhere the game knows its id.
    Reply travelCall(const std::string& token,const std::string& method,const std::string& body,int64_t now);
    Reply mapRead(const std::string& token,int64_t now,const std::string& x="",const std::string& y="",const std::string& area="");
    // What a game needs to show only this server's structures (policy `world`; ../mod/serverworld.h): the server's id, which
    // is the key of the ids it gives, and the ids of what this player may be handed that do not carry it (built before the
    // ids did, kept from an upload, or from a linked server). With the notice token.
    Reply worldIds(const std::string& token,int64_t now);
    // The structures other players built here that this player may be handed, as findQpidObjects answers them: every one
    // on a first read (or `since` of another process, or older than what is remembered), else only those changed after
    // `since`, and the ids of those removed or no longer handed to him since. Read with the notice token, every
    // `wait_ms`, so a game builds what another player built at once instead of at its next load of that area.
    Reply built(const std::string& token,const std::string& since,int64_t now);
    // The other half, for a game that is signed in to the game's own online service and so never uploads here (mod key game_service;
    // docs/design/online-coop.md): its mod says what this player has built, by the ids that service gave, and what he took down. The same rules as for an
    // upload. The answer lists what this player has said here before, with its place, so that a mod just started knows it.
    Reply builtSay(const std::string& token,const std::string& body,int64_t now);
    // Signs other players put up here (README "Signs, at once"): as built, for signs only (`t`, which built leaves out),
    // each as findQpidObjects answers it with its kind (`st`) and its comment (`cm`, whose `lp` is the sign's likes).
    Reply signs(const std::string& token,const std::string& since,int64_t now);
    Reply casesSay(const std::string& token,const std::string& body,int64_t now);
    Reply casesRead(const std::string& token,const std::string& since,const std::string& area,const std::string& x,const std::string& z,const std::string& radius,const std::string& run,const std::string& start,int64_t now);   // run: of a job, the one his game is in (0 none; empty: not said); start: when he began it (empty or 0: somebody else did)
    // Cargo handed from one player to another (policy `cargo`; handover.h, README "Cargo handed over"): a game says one
    // step of a hand-over ({"op":"offer|accept|withdraw|released|cannot|received",...}) and reads its own and those it
    // may take. `relay`: the relay id the game says it has (under identity keys the server's own record of it counts).
    Reply handoverSay(const std::string& token,const std::string& body,int64_t now);
    Reply handoverRead(const std::string& token,const std::string& relay,int64_t now);
    // Lost cargo (README "Lost cargo"; lostcargo.h): the game's mission calls go through `call`. The mod's read for its
    // player (notice token): his lost cargo that other players delivered, every one on a first read (or a `since` of
    // another process), else those delivered since; with `on` (the rule `cargo`) and the version to ask from next.
    Reply lostRead(const std::string& token,const std::string& since,int64_t now);
    // Vehicles left for the others (policy `cargo`, README "Vehicles left for the others"): a game says that its porter
    // left a vehicle ({"op":"park","kind","variant","paint","x","y","z","rot","area","pid"}: its id back), that he took
    // another player's ({"op":"take","id"}: 409 when someone was first), or that he drives his own again ({"op":"back",
    // "id"}); and reads, as cargo does, the vehicles of others and the ids of those gone since a version.
    Reply vehicleSay(const std::string& token,const std::string& body,int64_t now);
    Reply vehicleRead(const std::string& token,const std::string& since,int64_t now);
    // What happens to the world's enemies (policy `enemies`): a game says {"kind":"mule|camp|gazer","key":N,"value":V}
    // (a MULE down and how, a camp alarmed, a BT gone) and reads the others' since a version; each is kept an hour.
    Reply eventSay(const std::string& token,const std::string& body,int64_t now);
    Reply dashboardRead(const std::string& token,const std::string& signer,int64_t now,const json::Value& health);
    Reply dashboardToken(const std::string& signer,int64_t now);
    // The group story state (storystate.h, ../docs/design/group-story-state.md) for whoever may read the dashboard (the same
    // credentials and the same rule `dashboard`): the story announcements, early-finish questions and answers, cutscene votes
    // and story units of this server, from the caller's side. `since`: the version of his last answer; unchanged, no document.
    Reply storyStateRead(const std::string& token,const std::string& signer,int64_t now,const std::string& since);
    Reply eventRead(const std::string& token,const std::string& since,int64_t now);
    // Footpaths walked together (README "Footpaths walked together"): with the notice token, how many walks of other
    // players he may be handed came after `since` (a version this read gave), and their areas; every one on a first read.
    Reply footpathRead(const std::string& token,const std::string& since,int64_t now);
    // Map markers shared (README, "Map markers shared"; pins.h), under the policy's `map`: a game says its player's pins
    // ({"pins":[...]}: the whole set, which replaces his last) and reads the others' (the nearest players' sets first
    // with x and y, only that map's with area; under identity keys his choice of whom he is shown holds).
    Reply pinsSay(const std::string& token,const std::string& body,int64_t now);
    Reply pinsRead(const std::string& token,int64_t now,const std::string& x="",const std::string& y="",const std::string& area="");
    // Authenticated by Front's configured link key, with separate event-kind and object filters.
    Reply linkEvents(const EventFilter&,const Filter&,const std::string& body,int64_t now) const;
    void importEvents(const std::string& link,const std::string& server,const std::map<EventKey,LinkEvent>&,int64_t lease,int64_t now,const Filter& objectImport,const Filter& objectExport);
    // What happened while a player was away (journal.h, docs/design/group-menu.md): his lines, up to which he has read, and what waits for him.
    // version: the one he has already; the same again is answered with `unchanged`. Say: {"op":"seen","id"} or {"op":"undo","id"}.
    Reply journalRead(const std::string& token,const std::string& version,bool where,int64_t now);   // where: also where his things are that are not with him
    Reply journalSay(const std::string& token,const std::string& body,int64_t now);
    // A line for everybody about the group's story (groupstory.h): story, split or moved, by that player, with the orders that are new.
    void journalStory(const std::string& kind,const std::string& by,const std::string& name,const std::vector<int64_t>& orders,int64_t now);
    // Deliveries made together (policy `together`; together.h): a porter's game says an order it completed with the
    // players near ({"order","number","cases","premium","x","y","z","helpers":[relay ids],"me"}); each helper the relay's
    // own places put near is credited once, with likes in his like history. A game reads its own credits since a version.
    // `me`: the game's relay id, used under identity none only (under keys it is the token's key's).
    Reply togetherSay(const std::string& token,const std::string& body,int64_t now);
    Reply togetherRead(const std::string& token,const std::string& since,const std::string& me,int64_t now);
    // The owner's account key (identity::account of the host's launcher key; "" none): his signed calls are the
    // owner's actions in the API. Saved with the world.
    void setOwner(const std::string& account);
    std::string owner() const {std::lock_guard<std::mutex> g(lock_);return owner_;}
    // The host's game on a server that does not take keys (identity none): the account that game signs in as (the Steam
    // id, or the /k/NAME its launcher writes for an Epic copy), given by the host's launcher with each start (--host-account)
    // and not saved. That game is the host in the game's own matters (who leads the title screen, the host's vote in a
    // cutscene, the host's story facts, the hub), as the owner key's game is on a server with keys. It gives no owner rights: signed
    // calls are the owner's only with the owner key. Under keys it names nobody (a key's account signs in by ticket only).
    void setHostAccount(const std::string& account);
    std::string hostAccount() const {std::lock_guard<std::mutex> g(lock_);return host_;}
    bool isHost(const std::string& account) const {std::lock_guard<std::mutex> g(lock_);return isHostLocked(account);}   // the owner's key, or that game
    // A player of this world or its owner (signatures.h keeps the nonces of other keys apart).
    bool knownAccount(const std::string& key) const {std::lock_guard<std::mutex> g(lock_);return players_.count(key)||(!owner_.empty()&&key==owner_);}
    // One gateway call: `name` is the last path element ("createObject"), `body` the request body as received.
    Reply call(const std::string& token,const std::string& name,const std::string& body,int64_t nowSeconds);
    json::Value snapshot(uint64_t* generation=nullptr) const;   // and the count of changes it holds
    void restore(const json::Value&);
    bool dirty() const {std::lock_guard<std::mutex> g(lock_);return bool(dirty_);}
    // The file holds the changes up to `generation` (the count snapshot() gave; by default all of them).
    void saved(uint64_t generation=UINT64_MAX){std::lock_guard<std::mutex> g(lock_);dirty_.savedUpTo(generation);}
    // The size of the world file as last written (or refused for its size): from FullWorldFileBytes on, no new objects.
    void noteFileBytes(size_t bytes){std::lock_guard<std::mutex> g(lock_);full_=bytes>=FullWorldFileBytes;}
    bool full() const {std::lock_guard<std::mutex> g(lock_);return full_;}
    std::function<void(const std::string&)> log;   // one line per notable event (unknown calls, refusals)
    // Linked servers. This world's own id is made once and saved with it.
    std::string serverId() const {std::lock_guard<std::mutex> g(lock_);return serverId_;}
    void setServerId(const std::string& id);
    // This world's display name ("" none; serverNameText, else it throws). Saved with the world and given with what it
    // exports. `setLinkName`: the name a live link gives the server it takes from (--link NAME), the name its builders'
    // home has here while that server gives none of its own. Not saved: the link names it again at every start.
    std::string name() const {std::lock_guard<std::mutex> g(lock_);return name_;}
    void setName(const std::string&);
    void setLinkName(const std::string& server,const std::string& name);
    std::string homeName(const std::string& server) const;   // a server's display name here: its own, else its link's, else its id's first characters
    // Changes whenever anything an export could hold changes, and with every start of the process.
    std::string version() const {std::lock_guard<std::mutex> g(lock_);return versionLocked();}
    // The objects that pass `f`, as a document: the ones after id `after`, at most `limit` and about `bytes` of them
    // ("more" and "next" say whether and where to go on). Never an object that came from `forServer`.
    json::Value exportObjects(const Filter& f,const std::string& forServer,int64_t now,const std::string& after={},size_t limit=size_t(-1),size_t bytes=size_t(-1)) const;
    // Takes a document made by exportObjects. All of it is checked first: a document that is refused (it throws)
    // changed nothing. With `prune`, objects held from that server which the document no longer lists are removed.
    ImportResult importObjects(const json::Value& document,const Filter& f,bool prune,int64_t now);
    ImportResult importShared(const std::string& via,const std::vector<Shared>& list,const Filter& f,bool prune,int64_t now);
    size_t forget(const std::string& server);       // everything first built on, or received from, that server
    // One page for a linked server that asks (body: {"format":1,"server":ID,"have":VERSION,"after":ID}).
    Reply linkPull(const Filter& exportFilter,const std::string& body,int64_t now) const;
    struct Origin { std::string server,via;size_t objects=0; };
    std::vector<Origin> origins() const;
    size_t imported() const {std::lock_guard<std::mutex> g(lock_);return byOrigin_.size();}
    // Server policy and the players' choices (README, "Server policy"). The calls below that change something throw
    // std::runtime_error with the reason when they are refused, and then changed nothing.
    Policy policy() const {std::lock_guard<std::mutex> g(lock_);return policy_;}
    void setPolicy(const Policy&);
    // A player's own choices, "KEY=VALUE": offer_builds yes|no|ask|default, offer_old yes|no|default, member yes|no.
    void setPlayer(const std::string& id,const std::string& keyValue);
    // One line per player of this world, then one per builder known here only from imports (known=false).
    // `key`: his account key; `likes`: on his objects built here that are still his (a remnant's are nobody's).
    struct PlayerInfo { std::string id,name,key,offerBuilds,offerOld;bool known=true,member=false,banned=false;size_t shared=0,pending=0,kept=0,held=0,remnants=0,imported=0;int64_t likes=0; };
    std::vector<PlayerInfo> playerList() const;
    // The objects that wait: for their builder's answer (offer_builds ask), or for the owner (accept_offers review),
    // and the ones held because the policy does not let them be shared (`held`: build, member or limit).
    struct Waiting { std::string id,creator,name,type,held;int64_t area=0,updated=0;bool forBuilder=false; };
    std::vector<Waiting> waiting() const;
    // The owner: an object that waits for him is shared (accept) or kept for its builder only (reject). A held object
    // is shared only once the policy allows it (and its builder, if he was to be asked, said yes). With `player`,
    // every object of that player that waits for the owner, or is held and now allowed, is accepted. Returns how many.
    size_t review(const std::string& object,bool accept);
    size_t reviewPlayer(const std::string& player);
    // A player's answer for what waits for him or is held ("" = all of it): yes goes on as accept_offers says (a held
    // object only once the policy allows it), no keeps it his.
    size_t offer(const std::string& player,const std::string& object,bool yes);
    // A player takes back his objects ("" = all): with withdrawal "stay" what was shared stays as a remnant under his
    // name that no account owns; anything else, and everything with "go", is removed.
    struct Withdrawn { size_t remnants=0,removed=0; };
    Withdrawn withdraw(const std::string& player,const std::string& object);
    // The owner removes everything one builder has here (built, waiting, kept, remnants, and what came from him
    // through linked servers). Returns how many objects went.
    size_t removePlayer(const std::string& id);
    size_t resetWorldCargo(int64_t area);
    // The owner ends a player's sessions and passes (README, "Kick and ban"): his game's session, its sign-in
    // ticket, relay token and notice token. Under identity keys he is back only after a new start from his launcher.
    // Returns how many ended. `ban` does the same and, while it holds, refuses him everything that makes a session or a
    // pass and every launcher call (403); `ban(id,false)` lifts it. Saved with the world. Both throw for an unknown id.
    size_t kick(const std::string& id);
    void ban(const std::string& id,bool yes);
    bool banned(const std::string& account) const;     // by account key
    // The accounts of keys kicked or banned since the last call (under identity keys a relay id is someone's: made from
    // his key): the relay takes them off at once (relayEvictions in api.h, RelayConfig::evicted), not after its timeout.
    std::vector<std::string> takeEvictions(){std::lock_guard<std::mutex> g(lock_);auto out=std::move(evictions_);evictions_.clear();return out;}
    // The launcher's API (api.h): one account, by the key it signs in with. The documents are the API's answers;
    // apiChoices throws std::runtime_error with the reason when it is refused, and then changed nothing. It makes the
    // player when the key is new (as a sign-in would: the `players` setting applies), so his choices are in place
    // before his game first signs in.
    // Who is on the relay now (RelayConfig::online), for the policy's `online`. Not saved; without a relay the policy has none.
    void setOnline(std::vector<std::string> names){std::lock_guard<std::mutex> g(lock_);online_=std::move(names);onlineKnown_=true;}
    json::Value apiPolicy(int64_t now=0) const;          // with the server's clock (`time`), for the launcher's signatures
    json::Value apiPlayers() const;                       // the owner's: playerList and waiting as documents
    json::Value apiWaiting() const;
    json::Value apiMe(const std::string& key) const;
    json::Value apiMine(const std::string& key) const;
    void apiChoices(const std::string& key,const std::string& offerBuilds,const std::string& offerOld,const AccountSource& source={});
    // Who a player sees on the relay (README, "How many players one player sees"): his friend list (account keys; a
    // short key "a1b2 c3d4 e5f6 a7b8" names the one player of this world whose key begins so) and his choice
    // `show_others` everyone|friends|nobody|default ("" leaves it). Throws std::runtime_error with the reason when
    // refused, and then changed nothing; makes the player when the key is new, as apiChoices does.
    json::Value apiFriends(const std::string& key) const;
    // Strand contracts (README "Strand contracts"): the players he has a contract with (id, name, since) and the players
    // who have one with him, as his game made them with setStrand. Read only: the game makes and cancels them.
    json::Value apiContracts(const std::string& key) const;
    // Collections (../docs/COLLECTIONS.md; collections.cpp). `relayId`: the player's relay id (made from his key under
    // identity keys, else the one his launcher names; 0 none), for his spot. Both throw Refused with the status and the
    // reason, and then changed nothing. `owner`: the call is signed with the owner's key (the import setting `owner`).
    json::Value apiCollection(const std::string& key,const std::vector<std::string>& objects,int64_t nearMetres,const std::string& name,uint64_t relayId,int64_t now);
    json::Value apiImport(const std::string& key,const std::string& text,const std::string& place,uint64_t relayId,bool owner,int64_t now,const AccountSource& source={});
    // Where a player's game is, from the relay (about once a second for each player who says where he is). Not saved.
    void noteSpot(uint64_t relayId,const Spot&);
    bool spotOf(uint64_t relayId,Spot&) const;
    void apiSetFriends(const std::string& key,const std::vector<std::string>& add,const std::vector<std::string>& remove,const std::string& show,const AccountSource& source={});
    // What the relay holds for a broadcast player (relay.h RelayViewer), by his relay id. Only under identity keys is a
    // relay id someone's (made from his key: identity::relayId): there, his choice ("" none) and the relay ids of the
    // friends on his list who have keys. Elsewhere nothing but the cap. `cap`: the policy's near_cap.
    struct Viewer { std::string show;std::set<uint64_t> friends;int64_t cap=0; };
    Viewer relayViewer(uint64_t relayId) const;
    // For tests.
    size_t objects() const {std::lock_guard<std::mutex> g(lock_);return objects_.size();}
    std::string playerOf(const std::string& token) const;
private:
    // offerBuilds, offerOld: "" when the player chose nothing (the policy's value applies).
    // friends: account keys; showOthers: everyone|friends|nobody, "" when he chose nothing here.
    struct Player { unsigned colour=0;uint64_t relayId=0;std::string id,name,key,offerBuilds,offerOld,showOthers;bool member=false,banned=false;std::set<std::string> friends;stats::Totals stats;stats::Place travel;json::Value profile; };   // profile: profiles.h, null before his game said one
    Player* statsPlayer(uint64_t relayId); // lock held, player keys only
    const std::string* accountOf(uint64_t relayId) const;   // the same, his account; banned ones too
    // An imported object keeps where it was first built (originServer, originId), which server handed it over (via),
    // its builder's name there and the like count it arrived with; `likes` is that count plus what was given here.
    // `name` is the builder's name when it was built (kept for a remnant); `share` is "" for an object every player
    // is handed, else "kept" (its builder's only), "ask" (waits for its builder), "review" (waits for the owner) or
    // "held" (its builder's only because the policy does not let it be shared: `held` says why, build, member or
    // limit; `heldAsk`: its builder is still to be asked).
    // A remnant was withdrawn by its builder and stayed: nobody changes it, and its likes go to no one.
    // `home`: the display name of its first server as the record that brought it gave it ("" none given).
    // `kept`: why a kept object is kept: "choice" (its builder's), "owner" (the owner's review), "server" (accept_offers
    // never); "" in a world file from before. `stamp`: when its state last changed (stamps_; not saved).
    struct Object { std::string id,creator;json::Value post;int64_t updated=0;int64_t likes=0;
                    std::string originServer,originId,via,originName,home;int64_t originLikes=0;
                    std::string name,share,held,kept;bool remnant=false,heldAsk=false;uint64_t stamp=0;
                    std::string collection;bool costed=false;std::array<int64_t,6> cost{}; };   // imported from a collection: its source, what it carried
    struct Like { std::string to,from,object,type;int64_t time=0,points=0,autoPoints=0; };   // to: the object's builder
    mutable std::mutex lock_;
    std::function<std::string()> random_;
    std::map<std::string,Player> players_;          // by key
    std::map<std::string,std::string> tokens_;      // token -> player id
    std::map<std::string,Object> objects_;          // by object id
    std::vector<Like> likes_;                       // oldest first, at most MaxLikes
    uint64_t nextObject_=1;Dirty dirty_;bool full_=false;
    std::string serverId_,epoch_;uint64_t changes_=0;
    std::string name_;std::map<std::string,std::string> linkNames_;   // this world's display name; server id -> link name
    std::string homeLocked(const std::string& server,const std::string& given) const;
    std::map<std::pair<std::string,std::string>,std::string> byOrigin_;   // (origin server, id there) -> id here
    Policy policy_;
    AccountLimits accountLimits_; // transient; protected by lock_, checked only for a new insertion
    void admitAccount(const AccountSource&);
    // Identity: the owner's account, and the tickets and relay tokens the launchers took (by text).
    struct Pass { std::string account;uint64_t relayId=0;int64_t issued=0,used=0;bool publish=false; };   // used: first sign-in; a token's last HELLO
    std::string owner_;std::map<std::string,Pass> tickets_,relayTokens_,noticeTokens_,dashboardTokens_,jobTokens_;
    std::string host_;   // setHostAccount: not saved
    bool ticketGood(const Pass&,int64_t now) const;   // lock held
    // Whether the game of this account is the host's (lock held): the owner key's, or the host account's under identity none.
    bool isHostLocked(const std::string& key) const;
    bool hasHostLocked() const;   // a host is named at all (the owner key, or the host account under identity none)
    // An object's state changed (what notices, built and signs read). byStamp_ finds what changed after a stamp without
    // a walk over every object; an entry whose object is gone or stamped again since is skipped where it is read.
    uint64_t stamps_=0;std::map<uint64_t,std::string> byStamp_;
    void touch(Object& o){
        if(o.stamp){auto i=byStamp_.find(o.stamp);if(i!=byStamp_.end()&&i->second==o.id)byStamp_.erase(i);}
        o.stamp=++stamps_;
#ifndef MUTANT_WORLD_STAMP_INDEX
        byStamp_[o.stamp]=o.id;
#endif
#ifndef MUTANT_WORLD_AREA_INDEX
        byArea_[o.post.get("q").integer()].insert(o.id);
#endif
    }
    // Object ids by area (findQpidObjects): added by touch() and restore(); an id whose object is gone or now in
    // another area is dropped where it is read.
    std::map<int64_t,std::set<std::string>> byArea_;
    template<class F> void changedSince(uint64_t after,F each) const {   // each(object) in stamp order, stamps after `after`
        for(auto i=byStamp_.upper_bound(after);i!=byStamp_.end();++i){
            auto o=objects_.find(i->second);if(o!=objects_.end()&&o->second.stamp==i->first)each(o->second);}}
    void pruneStamps();   // drops the entries of removed objects once they outnumber the objects
    // An object removed (what built reads): its id with a stamp, the oldest forgotten past BuiltGoneMax.
    std::deque<std::pair<std::string,uint64_t>> gone_;uint64_t goneFloor_=0;
    board::Store board_;
    reports::Store reports_;   // what players told the host (reportSay); saved with the world
    handover::Store handovers_;   // cargo handed over (handoverSay); saved with the world
    cases::Store cases_;journal::Book journal_;
    void journalTake(int64_t now);   // what the ledger says has happened since, into the journal
    std::string nameOf(const std::string& account) const {const auto* p=playerById(account);return p?p->name:std::string();}
    std::map<std::string,cases::Place> casePlaces_;
    cases::Place casePlace(const std::string& holder,const std::string& where,const std::string& carrier,int64_t now) const;
    handover::Who handoverWho(const std::string& token,const Player& p,const std::string& relay) const;
    // Vehicles left for the others: kind (1 bike, 2 truck), variant and paint as the game words them, the place (game axes)
    // and rotation (row-major), and the relay id the owner's mod gave (pid).
    struct Parked { std::string id,owner;uint64_t pid=0;int64_t kind=0,variant=0,paint=0,area=0,placed=0;double x=0,y=0,z=0;std::array<double,9> rot{};uint64_t stamp=0; };
    std::map<std::string,Parked> parked_;std::deque<std::pair<std::string,uint64_t>> parkedGone_;uint64_t parkedFloor_=0;
    void parkedGoneId(const std::string& id){parkedGone_.emplace_back(id,++stamps_);if(parkedGone_.size()>VehicleGoneMax){parkedFloor_=parkedGone_.front().second;parkedGone_.pop_front();}}
    void parkedPrune(int64_t now);
    // leader: for an order's party, who said its start (only he may say its start or its end in failure again).
    struct Event { std::string by,leader,name,category;int64_t value=0,at=0,number=0;uint64_t stamp=0;std::vector<double> place,data;std::map<std::string,uint64_t> serials;
        std::map<std::string,std::pair<int64_t,int64_t>> dealt;bool everyone=false; };   // a hurt gazer: per player what he took (before his game began anew, since); everyone: who said it hears it too
    std::map<std::tuple<std::string,int64_t,int64_t>,Event> events_;   // (kind, key, party: 0 but for orders)
    struct LinkedEvents {std::string server;int64_t heard=0,lease=15;Filter objectImport,objectExport;std::map<EventKey,LinkEvent> entries;};
    std::map<std::string,LinkedEvents> linkedEvents_; // isolated by configured link, never re-exported or saved
    void appendLinkedEvents(json::Value& list,const std::string& player,uint64_t after,bool full,int64_t now) const;
    bool linkedParty(const EventKey&,int64_t now) const;
    static bool orderKind(const std::string& kind){return kind=="order"||kind=="unit"||kind=="caseready"||kind=="finishask"||kind=="finishvote";}
    std::map<std::string,std::deque<int64_t>> factSays_;         // per player: when he said a story fact (a flood limit)
    std::map<std::string,std::deque<int64_t>> flagSays_,settingSays_,subtitleSays_,titleSays_;   // per player: flood limits for order flags, settings, subtitles, titleflow
    std::map<std::string,std::deque<int64_t>> cutplanSays_,stepSays_;   // per player: when he said a plan or a step (flood limits)
    std::map<std::string,std::deque<int64_t>> timerSays_;       // per player: when he said a timer state (a flood limit)
    std::map<std::string,std::deque<int64_t>> cutsceneSays_;   // per player: when he said a cutscene state (a flood limit)
    std::string storyKey_;uint64_t storyRevision_=0;           // the group story state last served, and its revision (memory only)
    // A boss replay started and a replay boss's life last five minutes (a replay is joined from the private room soon
    // after it starts; a fight's life is said again while it runs).
    static int64_t eventKeep(const std::string& kind){
#ifndef MUTANT_CLEARED_EXPIRES
        if(kind=="cleared")return clearedareas::KeepSeconds;   // a cleared sphere runs out in the game: so does what the server holds of it
#endif
#ifndef MUTANT_VOIDOUT_EXPIRES
        if(kind=="voidout")return INT64_MAX;   // persistent terrain, no invented wall-clock expiry
#endif
#ifndef MUTANT_EVENTS_REPLAY_HOUR
        if(kind=="replay"||kind=="bosslife")return ReplayKeepSeconds;
#endif
        if(kind=="supply")return SupplyKeepSeconds;   // what was put into a structure stays with it
#ifndef MUTANT_TIMER_FOREVER
        if(kind=="timer")return TimerKeepSeconds;
#endif
#ifndef MUTANT_FACTS_KEEP
        if(kind=="fact")return storyfacts::KeepSeconds;   // the group's story progress stays with the server
#endif
#ifndef MUTANT_ORDERDONE_KEEP
        if(kind=="orderdone")return orderdone::KeepSeconds;
#endif
#ifndef MUTANT_ORDERFLAGS_KEEP
        if(kind=="orderclaim")return orderflags::ClaimKeepSeconds;
        if(kind=="setting")return orderflags::SettingKeepSeconds;
        if(kind=="subtitle")return orderflags::SubtitleKeepSeconds;
#endif
#ifndef MUTANT_TITLEFLOW_KEEP
        if(kind=="titleflow")return orderflags::TitleKeepSeconds;
#endif
        if(kind=="cutplan")return CutPlanKeepSeconds;
        if(kind=="step")return StepKeepSeconds;
        if(kind=="wear")return WearKeepSeconds;       // a durability is said again while its game is near
        if(kind=="cutscene")return cutscene::KeepSeconds;   // a state is said again every 10 s while its game is in the cutscene
        return kind=="level"?LevelKeepSeconds:kind=="rain"?RainKeepSeconds:orderKind(kind)?OrderKeepSeconds:EventKeepSeconds;}   // a level stays, rain a minute (it is said again while it falls), an order's party a day, the rest an hour
    void dropped(const std::string& id){
        pruneStamps();
#ifndef MUTANT_BUILT_GONE
        gone_.emplace_back(id,++stamps_);if(gone_.size()>BuiltGoneMax){goneFloor_=gone_.front().second;gone_.pop_front();}
#else
        (void)id;
#endif
    }
    std::string pass(std::map<std::string,Pass>& passes,const std::string& account,uint64_t relayId,int64_t now);
    Player& playerFor(const std::string& account,const char* why,const AccountSource& source={});   // made when new, within `players`
    size_t kickLocked(Player&);
    std::vector<std::string> evictions_,online_;bool onlineKnown_=false;
    struct ChatLine {uint64_t n=0;std::string name,text;unsigned colour=0;uint64_t from=0;};   // from: the player's number on the relay, by which others can silence them
    std::deque<ChatLine> chat_;uint64_t chatNext_=1;std::map<std::string,std::deque<int64_t>> chatTimes_;
    const Player* chatPlayer(const std::string& token,int64_t now);
    static Reply noticeTokenRefused();
    uint64_t relayIdOf(const std::string& account) const;   // under identity keys; 0 none
    Viewer viewerOf(uint64_t relayId) const;
    Reply signInLocked(const std::string& key,const std::string& displayName,const std::string& gateway,const AccountSource& source={});
    // What each player's game was handed per area (curate): kept so the same structures come back, saved with the world.
    struct Picks { int64_t asked=0;std::vector<std::string> ids; };
    std::map<std::string,std::map<int64_t,Picks>> picks_;   // player id -> area -> picks
    // Roads paved together: player id -> (paver, resource) -> what he put in; and the likes the players' paver
    // contributions earned (player id -> likes). Saved with the world.
    std::map<std::string,std::map<std::pair<int64_t,int64_t>,int64_t>> devoted_;
    std::map<std::string,int64_t> highwayLikes_;
    // Footpaths walked together (footpaths_world.h): the roads the players' games uploaded, by id. Saved with the world.
    std::map<std::string,footpaths::Road> roads_;
    bool walksShared(const Player&) const;
    bool roadFor(const footpaths::Road&,const std::string& player,int64_t now) const;
    void footpathsPrune(int64_t now);
    std::string roadId(const std::string& creator);
    json::Value footpathAnswer(const Player& me,const footpaths::Ask&,int64_t now);
    Reply footpathGateway(const Player& me,const std::string& name,const json::Value& in,int64_t now,bool& handled);
    void footpathsSave(json::Value& out) const;
    void footpathsLoad(const json::Value&);
    size_t footpathsDrop(const std::string& player);
    bool contributes(const Player&) const;          // do the other players get what he puts into pavers, now
    // Lost cargo: every mission by id; the calls; is a player's lost cargo handed to the others now; the old ones gone.
    std::map<std::string,lost::Mission> missions_;
    Reply missionCall(const Player&,const std::string& name,const json::Value& in,int64_t now);
    bool lostShared(const Player&) const;
    void lostPrune(int64_t now);
    // Wasted cargo (README "Wasted cargo"; wasted.h): every case by id; the game's three calls; the old ones gone.
    std::map<std::string,wasted::Bag> wasted_;
    Reply wastedCall(const Player&,const std::string& name,const json::Value& in,int64_t now);
    void wastedPrune(int64_t now);
    Candidate candidateOf(const Object&) const;
    void remember(const std::string& player,int64_t area,const std::vector<std::string>& ids,int64_t now);
    std::set<std::string> friendsOf(const std::string& player) const;   // the player ids of a player's friends (curate)
    std::string friendEntry(const std::string& key,const std::string& entry) const;   // an account key for a list entry, or it throws
    mutable std::map<std::string,uint64_t> relayIds_;    // account of a key -> its relay id (relayViewer)
    mutable std::map<uint64_t,std::string> travelAccounts_;mutable size_t travelIndexSize_=0; // rebuilt when the account set grows
    // Players by id (playerById, every gateway call) and by relay id (the relay's samples, noteTravel): keys of players_,
    // rebuilt when the account set grows (accounts are never removed), restore() replaces it, or (relay ids) a relay id,
    // a ban or the identity rule changes.
    mutable std::unordered_map<std::string,std::string> byId_;mutable size_t byIdSize_=0;
    std::unordered_map<uint64_t,std::string> byRelay_;size_t byRelaySize_=0;bool byRelayKeys_=false,byRelayStale_=true;
    Player* relayPlayer(uint64_t relayId);   // the unbanned player with this relay id, or null
    int64_t maintainedAt_=-1;                // the second noteTravel last ran cases_.maintain
    struct TravelState {int64_t at=0;bool play=false,vehicle=true;int64_t cases=-1;bool open=false;};   // open: he can be gone to
    std::map<uint64_t,TravelState> travelStates_;
    std::map<uint64_t,int64_t> travelNext_;
    std::map<uint64_t,std::deque<std::string>> travelNews_;
    std::map<uint64_t,Spot> spots_;                       // relay id -> where his game last was (collections)
    pins::Store pins_;                                    // each player's map pins, as his game last said them (memory only)
    together::Trails trails_;together::Book togetherBook_;   // deliveries made together: places of the last 90 s, credits
    std::map<uint64_t,std::string> togetherPlayers_;         // identity none: relay id -> player id, as his game said it
    uint64_t togetherRelay(const std::string& token,const Player&,const std::string& me);   // 0: unknown
    void togetherLikes(int64_t now);                        // credits whose helper is known now get their likes
    std::string freshId(const std::string& type,const std::string& creator);
    std::string versionLocked() const {return epoch_+"-"+std::to_string(changes_);}
    bool servedTo(const Object&,const std::string& player) const;          // may this player be handed it
    bool handsBack(const Object&,const std::string& player) const;         // his own, handed to him because the world is the server's
    std::string shareAfterOffer() const;                                   // what an offered upload becomes
    std::string blocked(const Player&,bool counted) const;                 // why this player may not share one more ("": he may)
    size_t offered(const std::string& player) const;                      // his objects that count for the limit
    Object& ownObject(const std::string& player,const std::string& object);
    std::string importedId(char type,const std::pair<std::string,std::string>& origin) const;
    Shared sharedOf(const Object&) const;
    json::Value objectResponse(const Object&) const;
    // An upload's body as it is stored and served: the account names in its materials ("mt", "rmt": "c" of each
    // contributor) kept only for players of this world, every other one "" (README "An object's own id").
    json::Value servedPost(const json::Value& post) const;
    Reply gateway(const Player&,const std::string& name,const json::Value& in,int64_t now);
    const Player* playerById(const std::string& id) const;
    std::string shownCreator(const Object&) const;   // the builder the games are told (its collection builder for an import from a collection)
    // Shared lockers (README "Shared lockers", lockers.h): the game's own mission calls for what is left at a facility.
    Lockers lockers_;
    // Strand contracts (README "Strand contracts", contracts.h): each player's, saved with the world. `preferred`: the
    // builders whose objects, locker cases and lost cargo come first for this player (none while the rule is off): his
    // contracts, and the players of this world his game names in `users` (findQpidObjects `u`).
    contracts::Store contracts_;
    std::set<std::string> preferred(const Player&,const json::Value& users=json::Value()) const;
    Reply relationships(const Player&,const json::Value& in) const;
    bool lockerShares(const std::string& creator) const;
    bool missionCall(const Player&,const std::string& name,const json::Value& in,int64_t now,Reply& out);
    // The game's leaderboards (README "Rankings", rankings.h): its six ranking calls, under the policy's `rankings`.
    Rankings rankings_;
    bool rankingCall(const Player&,const std::string& name,const json::Value& in,int64_t now,Reply& out);
    bool ranked(const std::string& player) const;   // counts on the boards: a player here, not banned
    bool fastTimers_=defaultFastTimers();
    void note(const std::string& line) const {if(log)log(line);}
};
// The player id for an account key: "zygo_" and 27 characters, the form the game's own ids have.
std::string playerId(const std::string& key);
// The builder the games are told for what a player imported from a collection (../docs/COLLECTIONS.md): a player id of
// the same form, one per importer and always the same for him (made from his player id), never a player's. `lookup`
// names it "Name · collection" (CollectionHome in the place of a server's name).
std::string collectionBuilderId(const std::string& importer);
constexpr const char* CollectionHome="collection";
}
