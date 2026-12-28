#include "core.h"
#include "strand.h"
#include "group_features.h"
#include "jobs.h"
#include "../common/fileio.h"
#include "../common/utf8.h"
#include <cctype>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cstdio>
#endif

namespace launcher {
static void safeAncestors(const std::filesystem::path& path) {
#ifdef MUTANT_OUTPUT_LINKS
    (void)path;return;
#endif
    for(auto p=path;!p.empty()&&p!=p.root_path();p=p.parent_path()) {
#ifdef _WIN32
        auto a=GetFileAttributesW(p.c_str());
        if(a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Refusing a reparse path.");
#else
        if(std::filesystem::is_symlink(std::filesystem::symlink_status(p)))throw std::runtime_error("Refusing a linked path.");
#endif
    }
}
[[maybe_unused]] static bool badHostPort(unsigned port){
#ifdef MUTANT_PORT_RANGE
    (void)port;return false;
#else
    return port<MinHostPort||port>MaxHostPort;
#endif
}
unsigned worldPort(const Session& s){
#ifndef MUTANT_PUBLIST_JOIN_PORT
    if(s.listed.on)return s.listed.port;
#endif
    if(s.serverPort)return s.serverPort;
    return s.port+ServerPortOffset;   // 49000 -> 49100
}
unsigned relayPort(const Session& s){
#ifndef MUTANT_PUBLIST_JOIN_RELAY
    if(s.listed.on)return s.listed.relayPort;
#endif
    return worldPort(s);
}
std::string worldPrefix(const Session& s){
#ifndef MUTANT_PUBLIST_JOIN_PREFIX
    if(s.listed.on)return s.listed.prefix;
#endif
    return "w"+std::to_string(s.secret);
}
namespace {std::string pathOf(const std::string& prefix){return prefix.empty()?std::string():"/"+prefix;}}   // a listed server may have no prefix
namespace {
// Group play: where this game reaches the server (the host's own game on loopback), and whether that is the host's PC.
std::string groupServer(const Session& s){return s.group==Group::Host?"127.0.0.1":s.server;}
[[maybe_unused]] bool loopback(const std::string& address){auto a=mod::peerAddress(address);return a&&(*a>>24)==127;}
}
std::string networkPeers([[maybe_unused]] const Session& s){
#ifndef MUTANT_GROUP_PEERS
    if(s.group!=Group::None)return groupServer(s);
#endif
    return "127.0.0.1";   // solo: nothing but this PC (the start ticket takes no empty value)
}
std::string relayAddress(const Session& s){return groupServer(s)+":"+std::to_string(relayPort(s));}
std::string worldAddress(const Session& s){
    if(s.group==Group::None)return {};   // solo: no server
    // A joiner who reaches the server on loopback is on the host's PC, so on the host's Steam account: the address
    // names him by his player id. The host and everybody on another PC are their own Steam accounts.
    std::string who;
#ifndef MUTANT_GROUP_SAME_PC
#ifdef MUTANT_GROUP_STEAM_IS_HOST
    if(s.group==Group::Join&&loopback(s.server)&&s.steam)who="/k/p"+std::to_string(s.playerId);
#endif
    if(s.group==Group::Join&&loopback(s.server)&&!s.steam)who="/k/p"+std::to_string(s.playerId);
#endif
#ifndef MUTANT_GROUP_EPIC_NAMED
    // The Epic copy or the Xbox app's, hosting or joining from any PC: a server that does not take keys knows a Steam
    // player by the Steam account the game signs in with, and these copies have none (Epic's sign-in failed: error 50000,
    // offline mode; the Xbox app's signs in without a token, mod/online.cpp skipToken).
    if(s.noSteam)who="/k/p"+std::to_string(s.playerId);
#endif
#ifndef MUTANT_GROUP_TICKET
    // A server that takes keys: the ticket the launcher took names the player (never an address anyone can write).
    if(!s.signInTicket.empty())who="/t/"+s.signInTicket;
#endif
    return "http://"+groupServer(s)+":"+std::to_string(worldPort(s))+pathOf(worldPrefix(s))+who+"/auth/ds";
}
std::string keylessAccount(const Session& s){
    if(s.group==Group::None)return {};
    // The same names as worldAddress gives the game without a ticket: a /k/NAME is that NAME, otherwise the Steam account's id.
    if((s.group==Group::Join&&loopback(s.server)&&!s.steam)||s.noSteam)return playerIdValid(s.playerId)?"p"+std::to_string(s.playerId):std::string();
    return s.account?std::to_string(76561197960265728ull+s.account):std::string();
}
std::string worldName(const std::string& player){
    // Well-formed UTF-8 without control characters: the same rule as the directory's names (common/utf8.h).
    if(!unicode::validText(player))return {};
    auto out=unicode::cut(player,16);   // at most 16 bytes, on a character boundary
    auto characters=[&]{size_t n=0;for(unsigned char c:out)if(c<0x80||c>=0xC0)++n;return n;};   // lead bytes
    while(characters()>12)out=unicode::cut(out,out.size()-1);   // at most 12 characters
    while(!out.empty()&&out.front()==' ')out.erase(0,1);
    while(!out.empty()&&out.back()==' ')out.pop_back();
    return out;
}
std::vector<std::string> worldArguments(const Session& s,const std::string& dataFile){
    if(s.group==Group::Host){
        // The group's server: the shared world and the relay on one port number (TCP and UDP), one key for both, on
        // every address of this PC (the host's game uses loopback, the others a LAN or VPN address from the invite).
        std::vector<std::string> a{"--port",std::to_string(worldPort(s)),"--bind","0.0.0.0","--prefix",worldPrefix(s),"--data",dataFile,"--idle-exit","21600"};
        // The rules for a new world (the server keeps an existing world's own and says so).
        if(s.policy!="friends"&&s.policy!="solo"&&s.policy!="public")throw std::runtime_error("The group server's rules are Friends, Solo archive or Public.");
#ifndef MUTANT_GROUP_POLICY
        for(auto more:{std::string("--policy"),s.policy})a.push_back(more);
#endif
#ifndef MUTANT_GROUP_NO_RELAY
        for(auto more:{std::string("--relay-port"),std::to_string(worldPort(s)),std::string("--relay-key"),worldPrefix(s)})a.push_back(more);
#endif
        // A server without a name is named after its host, so that a friend's playthrough of it is not called by its id.
#ifndef MUTANT_GROUP_NO_NAME
        if(auto name=worldName(s.name);!name.empty())for(auto more:{std::string("--default-name"),name})a.push_back(more);
#endif
        // The host's key is the owner's: his signed calls are the owner's actions on the running server.
        if(!s.ownerKey.empty())for(auto more:{std::string("--owner"),s.ownerKey})a.push_back(more);
        // ... and on a server without keys his game is named by the account it signs in as: the owner key never signs a
        // game in there, so without this no game would lead the group (the title flow, the host's cutscene vote). The server
        // uses it only while it does not take keys, and it gives no owner rights.
#ifndef MUTANT_GROUP_HOST_ACCOUNT
        if(auto host=keylessAccount(s);!host.empty())for(auto more:{std::string("--host-account"),host})a.push_back(more);
#endif
        return a;
    }
    return {};   // a joiner and a solo game run no server
}
// The chosen route challenge (Session::route) as a config key, or nothing. The mod checks the string's form when the
// config is read and decodes it whole when it starts.
static std::string routeKey(const Session& s){
#ifndef MUTANT_CONFIG_ROUTE_DROPPED
    return (s.route.empty()?std::string():",\"route\":\""+s.route+"\"");
#else
    (void)s;return {};
#endif
}
// Strandbox's own key (F6) beside the publishing opt-in: the player opens the editor without test mode or the debug
// menu (docs/players/strandbox.md).
[[maybe_unused]] static std::string strandboxKey(const Session& s){   // unused in the mutants that write no group config
#ifndef MUTANT_JOB_STRANDBOX_KEY_UNWRITTEN
    (void)s;return strandboxKeyConfig();
#else
    return {};
#endif
}
bool serviceOn(const Session& s){
    // A group's game on Steam with the server's notice token, which the mod needs to say what this player built; never the project's own server, which is for the Strandbox.
#ifndef MUTANT_GROUP_SERVICE_ANYWHERE
    return s.gameService&&s.group!=Group::None&&!s.mainServer&&!s.openPlay&&!s.noSteam&&!s.serverTestMode&&!s.noticeToken.empty();
#else
    return s.gameService;
#endif
}
std::string serviceRefusal(const Session& s){
#ifndef MUTANT_GROUP_SERVICE_SILENT
    if(!s.gameService||s.group==Group::None||s.mainServer||s.openPlay||s.noSteam||serviceOn(s))return {};
    return std::string(s.serverTestMode?"This server's rules turn test mode on":"This server gave your game no token")+", so your game cannot stay on its own online service here. Turn off \"Stay on the game's own online service\" to play on this server.";
#else
    (void)s;return {};
#endif
}
std::string firstName(const std::string& steam){
    std::string plain;for(char c:steam)if(c!='"'&&c!='\\')plain+=c;
#ifndef MUTANT_FIRST_NAME_LONG
    const auto name=unicode::playerTextOf(plain,32,32);             // 32 bytes: config()'s own rule
#else
    const auto name=unicode::playerTextOf(plain,64);
#endif
    return name.empty()?"Porter":name;}
std::string config(const Session& s) {
    if(!s.secret)throw std::runtime_error("A session needs a nonzero number.");
    if(s.name.empty())throw std::runtime_error("Type your name first.");
    if(s.name.size()>32)throw std::runtime_error("Your name is too long. There is room for 32 Latin letters, 16 Cyrillic or 10 Chinese, Japanese or Korean ones.");   // bytes: the relay's frame has that many
    if(!unicode::playerText(s.name,32)||s.name.find_first_of("\"\\")!=std::string::npos)throw std::runtime_error("Use a name without quotation marks, backslashes or invisible characters.");
#ifndef MUTANT_GROUP_PEER
    if(s.group!=Group::None){
        if(badHostPort(s.port))throw std::runtime_error("The host port must be 1024..65435.");
        // The mod's slot (0..15): 49000..49014 name it, any other port gives 0.
        auto slot=s.port>=49000&&s.port<=49014?s.port-49000:0u;
        // Group play: no peer. The server is the only address; the other players are shown (presence only) with their
        // names; the shared world is the server's own.
        auto server=groupServer(s);
        if(!mod::peerAddress(server))throw std::runtime_error("The group server's address must be a numeric IPv4 address.");
        if(!playerIdValid(s.playerId))throw std::runtime_error("This launcher has no player number yet. Start it again.");
#ifndef MUTANT_GROUP_KEY
        std::string key=worldPrefix(s);
#else
        std::string key="w"+std::to_string(s.secret^1);
#endif
#ifndef MUTANT_GROUP_RELAY_TOKEN
        if(!s.relayToken.empty())key=s.relayToken;   // a server that takes keys: this player's relay token, not the group's key
#endif
        std::string json="{\"server\":\""+server+"\",\"slot\":"+std::to_string(slot)+",\"nickname\":\""+s.name+"\",\"provider\":\"game\",\"session\":"+std::to_string(s.secret)
            +",\"required\":true,\"logging\":true,\"game_thread\":true,\"puppet_probe\":true,\"partner_tag\":true,\"others\":"+std::to_string(std::min(s.othersDrawn,32u))
#ifndef MUTANT_GROUP_NO_HELP
            +",\"help_page\":true,\"server_info\":true"   // hold F1, and P for the server page (../mod/README.md)
#endif
#ifndef MUTANT_GROUP_NO_GEAR
            // What other players wear and carry, on their bodies (../mod/README.md, "Other players' gear and carried cases").
            +",\"others_gear\":true,\"others_looks\":true,\"others_held\":true,\"others_gearlooks\":true,\"others_carry\":"+std::to_string(GroupCarried)
#endif
#ifndef MUTANT_GROUP_NO_APPLY
            // The parts that change the game, each proven in a live run: gear looks and the BB light, held props, steps and
            // voice from the others' bodies, and the grenades they throw (../docs/reference/features/others.md, sound-sync.md).
            +",\"others_gearlooks_apply\":true,\"others_held_apply\":true,\"others_sound_apply\":true,\"others_voice_apply\":true"
            +",\"throw_send\":true,\"throw_props_apply\":true"
#endif
            +",\"relay\":\""+relayAddress(s)+"\",\"relay_key\":\""+key+"\",\"player_id\":"+std::to_string(s.playerId)
#ifndef MUTANT_GROUP_PAIRS
            +",\"relay_mode\":\"broadcast\""   // publish once, the server copies to everyone near (../mod/README.md, "The broadcast mode")
#endif
            +",\"online_server\":\""+worldAddress(s)+"\""
#ifndef MUTANT_GROUP_BUILD_RECEIVED
            // Other players' structures built when they arrive (../mod/README.md, "Received structures built"): the
            // player's setting, on unless he turned it off; they skip the game's spacing and area checks.
#ifndef MUTANT_GROUP_BUILD_SETTING
            +",\"build_received\":"+std::string(s.buildReceived?"true":"false")
#else
            +",\"build_received\":true"
#endif
#ifndef MUTANT_GROUP_NO_BUILD_SOCIAL
            // and they show their builder's name and likes, a like given to his reaches him at once (../mod/README.md,
            // "Builder names and likes on received structures")
            +std::string(s.buildReceived?",\"build_social\":true":"")
#endif
#endif
#ifndef MUTANT_GROUP_NO_VEHICLES
            +",\"others_vehicles\":true"   // other players' trucks and bikes, and riding along (J)
            +",\"others_carts\":true"      // the floating carriers other players tow
            +",\"others_collision\":true,\"ride_camera\":true,\"save_guard\":true"   // other players' bodies stop you, a passenger's ride camera, no save while riding (../mod/collide.h, ridecam.h, saveguard.h)
#endif
#if !defined(MUTANT_GROUP_NO_PINGS)&&!defined(MUTANT_GROUP_PAIRS)   // pings need the broadcast mode: the mod refuses them over pairs
            +",\"group_pings\":true"   // B pings where this porter stands, L likes the nearest player, through the relay
            +",\"route_together\":true"   // K at the start of the chosen challenge starts it with the players near (../docs/ROUTES.md)
#endif
#ifndef MUTANT_GROUP_NOTICE_TOKEN
            // With the token: the notices, and the save's older strand offered while the server says his offer_old is
            // yes (../mod/README.md, "Offering your existing strand"); the server's word decides, so it is always on.
            +(s.noticeToken.empty()?std::string():std::string(",\"strand_notices\":true")
#ifndef MUTANT_GROUP_NO_ROADS
                +",\"group_roads\":true"   // the others' paver materials given in full (the game takes a share only)
#endif
#ifndef MUTANT_GROUP_NO_ENEMIES
                +",\"group_enemies\":true"   // MULEs down and camps alarmed through the server; its rule `enemies` decides
#endif
#ifndef MUTANT_GROUP_NO_ORDERS
                +",\"group_orders\":true"   // standard orders taken together by the players at one terminal
#endif
#ifndef MUTANT_GROUP_NO_ORDER_APPLY
                +",\"order_gate_apply\":true,\"order_hide_apply\":true"   // one player leads a story order, and the cuff's order list follows the group
#endif
#if !defined(MUTANT_GROUP_NO_TOGETHER)&&!defined(MUTANT_GROUP_PAIRS)
                +",\"group_together\":true"   // deliveries made with players near credited; the server's rule `together` decides
#endif
#ifndef MUTANT_GROUP_NO_CASE_LEDGER
                +",\"case_ledger\":true"   // cargo and story cargo shared through the server's case ledger; its rule `cargo` decides
#ifndef MUTANT_GROUP_NO_CASE_MARKERS
                +",\"case_markers\":"+(s.choices.caseMarkers?"true":"false")   // the shared story orders' cases on the HUD and the map
#endif
#endif
#ifndef MUTANT_GROUP_NO_WORLD_CARGO
                +",\"share_world_cargo\":true"   // the lost cargo the game generates in the open world is one item for the group (on with the ledger, written with it)
#endif
#ifndef MUTANT_GROUP_NO_SERVER_WORLD
                +(s.serverWorld.empty()?std::string():",\"server_world\":\""+s.serverWorld+"\"")
#endif
#ifndef MUTANT_GROUP_NO_MAP
                +",\"player_map\":true"   // the others on the game's map; the server's rules say whether anyone is listed
                +",\"player_hud\":true"   // and those not drawn as bodies as markers on the HUD
#endif
#ifndef MUTANT_GROUP_NO_CHAT
                +",\"chat\":true"   // Y, through the server; its rules say whether anyone may (../mod/README.md, "Text chat")
#if defined(MUTANT_GROUP_QUICK_CHAT_ALWAYS)
                +",\"quick_chat\":true"
#elif !defined(MUTANT_GROUP_NO_QUICK_CHAT)
                +(s.quickChat?",\"quick_chat\":true":"")   // hold X: fixed lines through the same chat, off unless chosen
#endif
#endif
#ifndef MUTANT_GROUP_NO_STATS
                +",\"player_stats\":true"   // P shows the server's leaderboards; its rule `stats` says whose (../mod/README.md, "Players on the server page")
#endif
#if !defined(MUTANT_GROUP_NO_TRAVEL)&&!defined(MUTANT_GROUP_PAIRS)   // the mod refuses travel over pairs
                +",\"travel\":true"   // P, Go to player; the server's rule `travel` (off by default) decides
#endif
#if !defined(MUTANT_GROUP_NO_COLOURS)&&!defined(MUTANT_GROUP_PAIRS)   // the mod refuses player_colours over pairs
                +",\"player_colours\":true"   // each player's colour from the server (Settings, Your colour); ../mod/README.md "Player colours"
#endif
#ifndef MUTANT_GROUP_OFFER_STRAND
                +",\"offer_strand\":true"
#endif
                +",\"strand_token\":\""+s.noticeToken+"\"")
#endif
            +groupFeaturesConfig(s)+groupChoicesConfig(s)+characterConfig(s)+statusScreenConfig(s)+ownLookConfig(s)+veteranConfig(s)+joinerConfig(s)+routeKey(s)+jobs::configKeys(s)
#ifndef MUTANT_JOB_TOKEN_OPTIN
            +(s.publishJobs&&!s.jobToken.empty()?",\"jobs\":true,\"strandbox\":true"+strandboxKey(s)+",\"job_token\":\""+s.jobToken+"\"":std::string())
#else
            +(s.jobToken.empty()?std::string():",\"jobs\":true,\"strandbox\":true"+strandboxKey(s)+",\"job_token\":\""+s.jobToken+"\"")
#endif
#ifndef MUTANT_GROUP_TEST_OWN
            +(s.serverFreeBuild?",\"free_build\":true":"")+(s.serverPowers?",\"powers\":true":"")
            +(s.serverTestMode?TestModeConfig:"")   // the server's rules, shown before the game started
#else
            +(s.testMode?TestModeConfig:"")
#endif
;
#ifndef MUTANT_GROUP_SERVICE_DROPPED
        if(serviceOn(s))json+=",\"game_service\":true";   // the mod itself leaves out what does not belong there
#endif
        json+=openPlayConfig(s,json);
        json+=keyChoicesConfig(s,json);   // job_board_key and hostile_key: only beside the jobs and hostile mode they belong to
        json+=std::string(",\"discovery_sha256\":\"")+mod::discovery::PinnedHash+"\"}\n";
        mod::parseConfig(json);
        return json;
    }
#endif
    // Solo: the game-thread hook and nothing networked: no server, no peer, no other player. The mod takes such a
    // config as one that runs alone (mod/config.cpp). The network-only self_tick setup draws nothing.
#ifndef MUTANT_CONFIG_PLAY
    const std::string play="\"game_thread\":true,\"puppet_probe\":true,\"help_page\":true";
#else
    const std::string play="\"self_tick\":true";
#endif
    std::string json="{\"slot\":0,\"nickname\":\""+s.name+"\",\"provider\":\"game\",\"session\":"+std::to_string(s.secret)+",\"required\":true,\"logging\":true,"+play+routeKey(s)+(s.testMode?TestModeConfig:"")
#ifndef MUTANT_SOLO_NO_STRANDBOX
        +",\"jobs\":true,\"strandbox\":true"+strandboxKey(s)   // building and trying jobs needs no server; only publishing does
#endif
        +",\"discovery_sha256\":\""+mod::discovery::PinnedHash+"\"}\n";
    {const std::string off=statusScreenConfig(s)+ownLookConfig(s)+veteranConfig(s);if(!off.empty())json.insert(json.rfind('}'),off);}   // the mod status screen turned off, the player's own look and what he goes through by itself, here
    mod::parseConfig(json); // Use the production schema before writing anything.
    return json;
}
std::string settingsText(const std::string& ini,const std::vector<std::pair<std::string,std::string>>& values) {
#ifndef MUTANT_STRAND_SETTINGS_KEEP
    std::string out=ini;
#else
    std::string out;(void)ini;
#endif
    for(auto& v:values)out=strand::iniSet(out,"launcher",v.first,v.second);
    return out;
}
std::string readSettingsFile(const std::filesystem::path& path) {
    std::error_code ec;
    if(!std::filesystem::exists(path,ec)&&!ec)return {};
    std::ifstream f(path,std::ios::binary);
#ifndef MUTANT_SETTINGS_UNREADABLE
    if(!f)throw std::runtime_error("The settings file cannot be read: "+path.filename().string());
    std::string text((std::istreambuf_iterator<char>(f)),{});
    if(f.bad())throw std::runtime_error("The settings file cannot be read: "+path.filename().string());
    return text;
#else
    return std::string((std::istreambuf_iterator<char>(f)),{});
#endif
}
void atomicWrite(const std::filesystem::path& path,const std::string& bytes) {
    safeAncestors(path);
    std::filesystem::create_directories(path.parent_path());
    // A trusted, quiescent per-user data folder is required (same as the proxy). The old file stays whole when the write
    // or the move fails (a full disk, a locked file): common::replaceFile flushes to the disk and checks every step.
    std::string why;
    if(!common::replaceFile(path,bytes,why)) {
        // Held open by another program past the short waits: when the file already holds exactly these bytes (the same
        // session written again) nothing is lost, and the caller goes on. Any other content is a real failure.
#ifndef MUTANT_ATOMIC_SAME_BYTES
        std::error_code ec;std::ifstream have(path,std::ios::binary);
        if(have&&!std::filesystem::is_directory(path,ec)){
            std::string text((std::istreambuf_iterator<char>(have)),{});
            if(!have.bad()&&text==bytes)return;
        }
#endif
        throw std::runtime_error("Cannot replace launcher configuration ("+why+").");
    }
}
world::identity::Keys playerKeys(const std::filesystem::path& file) {
    namespace id=world::identity;
#ifndef MUTANT_KEYS_KEEP
    std::ifstream f(file,std::ios::binary);
    if(f) {
        std::string text((std::istreambuf_iterator<char>(f)),{});id::Seed seed{};
        auto at=text.find("ed25519-seed ");
        if(at==std::string::npos||!id::unhex(text.substr(at+13,64),seed.data(),seed.size()))
            throw std::runtime_error("The player key file "+file.filename().string()+" cannot be read. Move it away to make a new key (on servers that take keys you are then a new player).");
        return id::keysFromSeed(seed);
    }
#endif
    auto k=id::makeKeys();
    atomicWrite(file,"# OpenStrand player key: made once by this launcher, never sent anywhere. Keep it private;\n"
                     "# on a server that takes keys it is you. Deleting it makes you a new player there.\n"
                     "ed25519-seed "+id::hex(k.seed)+"\n");
    return k;
}
void writeConfig(const std::filesystem::path& data,const Session& s) {
    auto bytes=config(s);
    atomicWrite(data/"redirect-data"/"mod"/"mod.json",bytes);
}
// Setup (what goes where, receipts, the one button): install.h, shared with Setup.
std::string ticket(const release_startup::Values& values,const std::string& target,uint64_t now) {
    auto v=values;v["target"]=target;v["expires"]=std::to_string(now+120);
    if(!release_startup::valid(v,release_startup::wide(target),now))throw std::runtime_error("Invalid isolated launch paths or policies.");
    std::string out;
    for(auto& e:v)out+=e.first+"="+e.second+"\n";
    // Reject newline injection, duplicates and non-ASCII before publication.
    if(release_startup::parse(out)!=v)throw std::runtime_error("Invalid launch ticket text.");
    return out;
}
std::string comfortTicket(const std::string& data,const std::string& target,uint64_t now) {
    release_startup::Values v{{"COOP_MODULE_INSTANCE",data},{"COOP_NETWORK_POLICY","game"},{"target",target},{"expires",std::to_string(now+120)}};
    if(!release_startup::valid_comfort(v,release_startup::wide(target),now))throw std::runtime_error("Invalid start of the normal game.");
    std::string out;for(auto& e:v)out+=e.first+"="+e.second+"\n";
    if(release_startup::parse(out)!=v)throw std::runtime_error("Invalid launch ticket text.");
    return out;
}
void backup(const std::filesystem::path& data,const std::filesystem::path& destination) {
    safeAncestors(data/"redirect-data");safeAncestors(destination);
    auto root=std::filesystem::weakly_canonical(data/"redirect-data");
    if(std::filesystem::exists(destination))throw std::runtime_error("Choose a new backup folder.");
    auto dest=std::filesystem::weakly_canonical(destination);
    if(dest==root||dest.string().find(root.string()+std::string(1,std::filesystem::path::preferred_separator))==0)throw std::runtime_error("Backup must be outside the save tree.");
    // Only these isolated trees, never a user-supplied real-save source or mod DLLs/logs.
    for(auto leaf:{"local","roaming","documents","savedgames","profile"}) {
        auto from=root/leaf;
        safeAncestors(from);
        if(!std::filesystem::exists(from))continue;
        for(auto& e:std::filesystem::recursive_directory_iterator(from)) {
            (void)e;
#ifndef MUTANT_BACKUP_LINKS
            safeAncestors(e.path());
            if(e.is_regular_file()&&std::filesystem::hard_link_count(e.path())!=1)throw std::runtime_error("Refusing hard-linked saves.");
#endif
        }
        if(std::filesystem::is_symlink(std::filesystem::symlink_status(from)))throw std::runtime_error("Refusing linked save folders.");
        auto to=dest/leaf;std::filesystem::create_directories(to);
        std::filesystem::copy(from,to,std::filesystem::copy_options::recursive);
    }
}
namespace {
bool digit(char c){return c>='0'&&c<='9';}
// "a.b.c.d" at i (each part 1..3 digits, not inside a longer number or version string): its length, else 0.
[[maybe_unused]] size_t ipv4(const std::string& s,size_t i,unsigned parts[4]) {
    if(i&&(digit(s[i-1])||s[i-1]=='.'))return 0;
    size_t p=i;
    for(int k=0;k<4;++k){
        size_t start=p;unsigned v=0;while(p<s.size()&&digit(s[p])&&p-start<3)v=v*10+unsigned(s[p++]-'0');
        if(p==start||v>255)return 0;
        parts[k]=v;
        if(k<3){if(p>=s.size()||s[p]!='.')return 0;++p;}
    }
    if(p<s.size()&&(digit(s[p])||s[p]=='.'))return 0;
    return p-i;
}
bool startsNoCase(const std::string& s,size_t i,const char* word){
    for(size_t k=0;word[k];++k){if(i+k>=s.size())return false;char c=s[i+k];if(c>='A'&&c<='Z')c=char(c+32);if(c!=word[k])return false;}
    return true;
}
// The newest regular file in `folder` whose name starts with `prefix`; empty when there is none.
std::filesystem::path newest(const std::filesystem::path& folder,const std::string& prefix) {
    std::filesystem::path best;std::filesystem::file_time_type when{};std::error_code ec;
    for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)){
        auto name=it->path().filename().string();std::error_code e2;
        if(name.rfind(prefix,0)!=0||name.size()<4||name.substr(name.size()-4)!=".log"||!it->is_regular_file(e2))continue;
        auto t=it->last_write_time(e2);if(e2)continue;
        if(best.empty()||t>when){best=it->path();when=t;}
    }
    return best;
}
// The last `lines` lines of a log as plain ASCII (the proxy writes UTF-16LE; other bytes become '?'), at most 64 KiB read.
std::string tail(const std::filesystem::path& file,size_t lines) {
    std::ifstream f(file,std::ios::binary);if(!f)return "(unreadable)\n";
    f.seekg(0,std::ios::end);auto size=std::streamoff(f.tellg());const std::streamoff window=64*1024;
    auto from=size>window?size-window:0;from-=from%2;f.seekg(from);
    std::string raw(size_t(size-from),'\0');f.read(raw.data(),std::streamsize(raw.size()));raw.resize(size_t(f.gcount()));
    size_t zeros=0;for(size_t i=1;i<raw.size();i+=2)zeros+=raw[i]==0;
    bool wide=raw.size()>=2&&zeros*4>raw.size();
    std::string text;
    for(size_t i=0;i<raw.size();i+=wide?2:1){
        unsigned char c=static_cast<unsigned char>(raw[i]);bool plain=!wide||(i+1<raw.size()&&raw[i+1]==0);
        if(wide&&i==0&&c==0xff)continue;                       // byte-order mark
        text+=(plain&&(c=='\n'||c=='\t'||(c>=32&&c<127)))?char(c):(c=='\r'?'\0':'?');
    }
    std::string clean;for(char c:text)if(c)clean+=c;
    size_t at=clean.size(),seen=0;
    while(at>0){--at;if(clean[at]=='\n'&&at+1<clean.size()&&++seen>lines){++at;break;}}
    return clean.substr(at);
}
}
std::string redact(const std::string& in) {
    std::string out;out.reserve(in.size());
    for(size_t i=0;i<in.size();) {
        [[maybe_unused]] unsigned parts[4];
#ifndef MUTANT_DIAG_EPIC_ACCOUNT
        // The Epic copy's account: 32 hex digits, the folder under DeathStrandingDC and the id after epic_ in a save.
        {   bool hit=false;
            for(const char* lead:{"deathstrandingdc\\","deathstrandingdc/","epic_"}) {
                size_t n=std::char_traits<char>::length(lead);if(!startsNoCase(in,i,lead))continue;
                size_t d=i+n;while(d<in.size()&&std::isxdigit(static_cast<unsigned char>(in[d])))++d;
                if(d-(i+n)==32){out.append(in,i,n);out+="<epic-account>";i=d;hit=true;break;}
            }
            // The Xbox app's copy: its save folder (the player's Xbox number, 16 hex digits, "_" and 32) and the save user, ms_ and 32.
            auto hex=[&](size_t at,size_t n){size_t d=at;while(d<in.size()&&std::isxdigit(static_cast<unsigned char>(in[d])))++d;return d-at==n;};
            for(const char* lead:{"xgs\\","xgs/","ms_"}) {
                size_t n=std::char_traits<char>::length(lead);if(hit||!startsNoCase(in,i,lead))continue;
                const size_t at=i+n,folder=lead[0]=='x'?17:0;
                if(folder&&!(hex(at,16)&&at+16<in.size()&&in[at+16]=='_'))continue;
                if(hex(at+folder,32)){out.append(in,i,n);out+="<xbox-account>";i=at+folder+32;hit=true;}
            }
            if(hit)continue;
        }
#endif
#ifndef MUTANT_DIAG_STEAM_ACCOUNT
        // Steam accounts: the 32-bit number that names save and userdata folders ("account N" in the mod's log too),
        // steam_<64-bit id> inside saves, and 64-bit ids (7656119...). Each one finds a player's Steam profile.
        {   bool hit=false;
            for(const char* lead:{"deathstrandingdc\\","deathstrandingdc/","deathstranding\\","deathstranding/","userdata\\","userdata/","account ","account=","steam_"}) {
                size_t n=std::char_traits<char>::length(lead);if(!startsNoCase(in,i,lead))continue;
                size_t d=i+n;while(d<in.size()&&digit(in[d]))++d;
                if(d-(i+n)>=3){out.append(in,i,n);out+="<steam-account>";i=d;hit=true;break;}
            }
            if(hit)continue;
            if(in.compare(i,7,"7656119")==0&&(i==0||!digit(in[i-1]))){size_t d=i;while(d<in.size()&&digit(in[d]))++d;if(d-i==17){out+="<steam-id>";i=d;continue;}}
        }
#endif
#ifndef MUTANT_DIAG_SECRET
        // "session":123 (config, status lines) and session=123 / session 123 (logs).
        if(startsNoCase(in,i,"session")&&(i==0||!((in[i-1]>='a'&&in[i-1]<='z')||(in[i-1]>='A'&&in[i-1]<='Z')))) {
            size_t p=i+7;while(p<in.size()&&(in[p]=='"'||in[p]==':'||in[p]=='='||in[p]==' '))++p;
            size_t d=p;while(d<in.size()&&digit(in[d]))++d;
            if(d>p&&p>i+7){out.append(in,i,p-i);out+="<hidden>";i=d;continue;}
        }
        // Invite codes: DS- followed by the code's letters and digits.
        if(in.compare(i,3,"DS-")==0&&(i==0||!((in[i-1]>='A'&&in[i-1]<='Z')||digit(in[i-1])))) {
            size_t p=i+3;while(p<in.size()&&((in[p]>='A'&&in[p]<='Z')||digit(in[p])||in[p]=='-'))++p;
            if(p-i>=11){out+="DS-<hidden>";i=p;continue;}
        }
#endif
#ifndef MUTANT_DIAG_GROUP_KEY
        // A group's key in its other forms: the group invite (DSG-...), the server's secret path element (/w123...,
        // in online_server and in the mod's log) and the relay key ("relay_key":"...").
        if(in.compare(i,4,"DSG-")==0&&(i==0||!((in[i-1]>='A'&&in[i-1]<='Z')||digit(in[i-1])))) {
            size_t p=i+4;while(p<in.size()&&((in[p]>='A'&&in[p]<='Z')||digit(in[p])||in[p]=='-'))++p;
            if(p-i>=12){out+="DSG-<hidden>";i=p;continue;}
        }
#ifndef MUTANT_DIAG_TICKET
        // A sign-in ticket in its address (/t/TICKET/, identity keys).
        if(in.compare(i,3,"/t/")==0) {
            size_t p=i+3;while(p<in.size()&&((in[p]>='a'&&in[p]<='z')||(in[p]>='A'&&in[p]<='Z')||digit(in[p])))++p;
            if(p-i>=4&&p<in.size()&&in[p]=='/'){out+="/t/<hidden>";i=p;continue;}
        }
#endif
        if(in[i]=='/'&&i+2<in.size()&&in[i+1]=='w'&&digit(in[i+2])) {
            size_t p=i+2;while(p<in.size()&&digit(in[p]))++p;
            if(p-i<=12&&(p==in.size()||in[p]=='/'||in[p]=='"'||in[p]==' '||in[p]=='\n'||in[p]=='\r')){out+="/w<hidden>";i=p;continue;}
        }
#ifndef MUTANT_DIAG_JOB_TOKEN
        if(startsNoCase(in,i,"job_token")&&(i==0||!std::isalnum(static_cast<unsigned char>(in[i-1])))){
            size_t p=i+9;while(p<in.size()&&(in[p]=='"'||in[p]==':'||in[p]=='='||in[p]==' '))++p;
            size_t d=p;while(d<in.size()&&std::isalnum(static_cast<unsigned char>(in[d])))++d;
            if(d>p&&p>i+9){out.append(in,i,p-i);out+="<hidden>";i=d;continue;}
        }
#endif
#ifndef MUTANT_DIAG_NOTICE_TOKEN
        // A game's notice token ("strand_token":"...", ../mod/README.md "Strand notices"): it reads his builds' states.
        if(startsNoCase(in,i,"strand_token")&&(i==0||!((in[i-1]>='a'&&in[i-1]<='z')||(in[i-1]>='A'&&in[i-1]<='Z')))) {
            size_t p=i+12;while(p<in.size()&&(in[p]=='"'||in[p]==':'||in[p]=='='||in[p]==' '))++p;
            size_t d=p;while(d<in.size()&&((in[d]>='a'&&in[d]<='z')||(in[d]>='A'&&in[d]<='Z')||digit(in[d])))++d;
            if(d>p&&p>i+12){out.append(in,i,p-i);out+="<hidden>";i=d;continue;}
        }
#endif
        if(startsNoCase(in,i,"relay_key")&&(i==0||!((in[i-1]>='a'&&in[i-1]<='z')||(in[i-1]>='A'&&in[i-1]<='Z')))) {
            size_t p=i+9;while(p<in.size()&&(in[p]=='"'||in[p]==':'||in[p]=='='||in[p]==' '))++p;
            size_t d=p;while(d<in.size()&&((in[d]>='a'&&in[d]<='z')||(in[d]>='A'&&in[d]<='Z')||digit(in[d])||in[d]=='-'||in[d]=='_'))++d;
            if(d>p&&p>i+9){out.append(in,i,p-i);out+="<hidden>";i=d;continue;}
        }
#endif
#ifndef MUTANT_DIAG_ADDRESS
        if(digit(in[i]))if(size_t n=ipv4(in,i,parts)) {
            // This PC's loopback stays; any other address keeps its first two numbers (enough to tell LAN, VPN, internet).
            if(parts[0]==127||(parts[0]==0&&parts[1]==0))out.append(in,i,n);
            else out+=std::to_string(parts[0])+"."+std::to_string(parts[1])+".x.x";
            i+=n;continue;
        }
#endif
#ifndef MUTANT_DIAG_USER
        // C:\Users\name\ and /Users/name/ (any drive, either slash): the name is replaced.
        if((in[i]=='\\'||in[i]=='/')&&startsNoCase(in,i+1,"users")&&i+6<in.size()&&(in[i+6]=='\\'||in[i+6]=='/')) {
            size_t p=i+7,e=p;while(e<in.size()&&in[e]!='\\'&&in[e]!='/'&&in[e]!='\n'&&in[e]!='"'&&in[e]!='\t')++e;
            if(e>p){out.append(in,i,p-i);out+="<user>";i=e;continue;}
        }
#endif
        out+=in[i++];
    }
    return out;
}
std::string diagnostics(const std::filesystem::path& data,const std::string& header) {
    auto mod=data/"redirect-data"/"mod";auto proxy=data/"redirect-data";
    std::string out="OpenStrand diagnostics\n"+header;
    if(out.back()!='\n')out+='\n';
    out+="data folder: "+data.string()+"\n\n== mod.json ==\n";
    {std::ifstream f(mod/"mod.json",std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(f)),{});
     out+=f||!bytes.empty()?bytes.substr(0,4096)+"\n":"(missing)\n";}
    out+="\n== files ==\n";
    for(auto& folder:{data,proxy,mod}) {
        std::error_code ec;size_t listed=0;
        for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end&&listed<80;it.increment(ec),++listed) {
            std::error_code e2;bool dir=it->is_directory(e2);auto size=dir?0:it->file_size(e2);
            out+=(dir?"[folder] ":"")+std::filesystem::relative(it->path(),data,e2).generic_string()+(dir?"":"  "+std::to_string(size)+" bytes")+"\n";
        }
        if(ec)out+="(cannot list "+std::filesystem::relative(folder,data,ec).generic_string()+")\n";
    }
    struct Part{const char* title;std::filesystem::path folder;const char* prefix;size_t lines;};
    for(auto& part:{Part{"mod log",mod,"mod-",300},Part{"proxy log",proxy,"redirect-",200},Part{"crash record",proxy,"crash-",200}}) {
        auto file=newest(part.folder,part.prefix);
        out+="\n== "+std::string(part.title)+(file.empty()?" ==\n(none)\n":": "+file.filename().string()+" ==\n"+tail(file,part.lines));
        if(out.back()!='\n')out+='\n';
    }
    out=redact(out);
#ifndef MUTANT_DIAG_BOUND
    if(out.size()>DiagnosticsMax){const std::string cut="\n(report shortened)\n";out.resize(DiagnosticsMax-cut.size());out+=cut;}
#endif
    return out;
}
DiagnosticsResult diagnosticsResult(unsigned long code,const std::string& result,const std::string& output) {
    DiagnosticsResult r;std::string text=result;if(text.compare(0,3,"\xef\xbb\xbf")==0)text.erase(0,3);
    auto lines=[](const std::string& s){std::vector<std::string> out;std::istringstream in(s);std::string l;
        while(std::getline(in,l)){while(!l.empty()&&(l.back()=='\r'||l.back()==' '))l.pop_back();if(!l.empty())out.push_back(l);}return out;};
    auto got=lines(text);
    // The result file decides, not the exit code: a zip that is saved is saved.
#ifndef MUTANT_DIAG_EXIT_CODE
    r.ok=!got.empty()&&got[0].rfind("OK ",0)==0&&got[0].size()>3;
#else
    r.ok=!code&&!got.empty()&&got[0].rfind("OK ",0)==0;
#endif
    if(r.ok)r.zip=got[0].substr(3);
#ifndef MUTANT_DIAG_REASON
    else if(!got.empty()&&got[0].rfind("ERR ",0)==0)r.reason=got[0].substr(4);
#endif
    else {
        r.reason="Windows PowerShell ended with code "+std::to_string(code)+" and no result";
#ifndef MUTANT_DIAG_OUTPUT
        auto said=lines(output);if(!said.empty())r.reason+=": "+said[0].substr(0,300);
#endif
    }
    for(size_t i=1;i<got.size();++i)if(got[i].rfind("NOTE ",0)==0)r.notes.push_back(got[i].substr(5));
    if(!r.ok){auto said=lines(output);for(size_t i=0;i<said.size()&&i<20;++i)r.notes.push_back("output: "+said[i].substr(0,300));}
    return r;
}
std::string groupInvite(uint32_t secret,unsigned serverPort,const std::vector<ci_route>& routes,uint64_t steamHost) {
    if(!secret||serverPort<MinHostPort||serverPort>65535||(routes.empty()&&!steamHost)||routes.size()>CI_MAX_ROUTES)return {};
    ci_invite v{};v.secret=secret;v.port=uint16_t(serverPort);v.n=int(routes.size());
    for(size_t i=0;i<routes.size();++i)v.route[i]=routes[i];
    if(steamHost){v.flags|=CI_FLAG_STEAM;v.steam_lobby=steamHost;}
    char code[CI_CODE_MAX];return ci_encode(&v,GroupPrefix,code,sizeof(code))?std::string(code):std::string();
}
std::string handlerCode(const std::string& text) {
    static const std::string scheme="openstrand://";
    auto a=text.find_first_not_of(" \t\r\n");if(a==std::string::npos||text.find('#')!=std::string::npos)return text;
    auto b=text.find_last_not_of(" \t\r\n");auto link=text.substr(a,b-a+1);
    if(link.size()<=scheme.size())return text;
    for(size_t i=0;i<scheme.size();++i)if(std::tolower(static_cast<unsigned char>(link[i]))!=scheme[i])return text;
#ifdef MUTANT_OPENSTRAND_SCHEME
    return text;
#endif
    auto code=link.substr(link.rfind('/')+1);
    return code.empty()?text:code;
}
int recognise(const std::string& raw,cr_result& result,bool& group) {
    group=false;
    auto text=handlerCode(raw);
    int kind=coop_recognise(text.data(),text.size(),Prefix,&result);
#ifndef MUTANT_GROUP_INVITE_KIND
    // The kit says "an invite for another game" for the other prefix of this game: read it as what it is.
    if(kind==CR_ERROR&&result.error==CI_WRONG_GAME){
        cr_result other{};int k=coop_recognise(text.data(),text.size(),GroupPrefix,&other);
        if(k!=CR_ERROR||other.error!=CI_WRONG_GAME){result=other;group=true;kind=k;}
    }
#else
    if(kind==CR_ERROR){cr_result other{};int k=coop_recognise(text.data(),text.size(),GroupPrefix,&other);if(k==CR_INVITE||k==CR_LINK){result=other;return k;}}
#endif
#ifndef MUTANT_GROUP_TYPED_ADDRESS
    // "DSG-... 203.0.113.5" (reach.h addTyped), or a whole message with the invite in it: the invite is what counts.
    if(kind==CR_ERROR){char name[CI_NAME_MAX+1];ci_invite found{};if(ci_find_invite(text.data(),text.size(),GroupPrefix,&found,name)){result=cr_result{};result.invite=found;group=true;return result.kind=CR_INVITE;}}
#endif
    return kind;
}
int groupRoute(const ci_invite& invite,const std::vector<bool>& answered) {
    for(int i=0;i<invite.n&&i<int(answered.size());++i) {
#ifndef MUTANT_GROUP_ROUTE
        if(answered[size_t(i)])return i;
#else
        return i;
#endif
    }
    return -1;
}
Session groupJoin(const ci_invite& invite,int route,Session mine) {
    if(!invite.secret||invite.port<1024)throw std::runtime_error("This is not a group invite this version can use. Ask for a new one.");
    if(route<0||route>=invite.n)throw std::runtime_error("The group's server did not answer. Ask the host to start it, check the invite and the host's Windows Firewall, then try again.");
    auto& ip=invite.route[route].ip;
    mine.group=Group::Join;mine.secret=invite.secret;mine.serverPort=invite.port;
    mine.port=invite.port>=MinHostPort+ServerPortOffset?unsigned(invite.port)-ServerPortOffset:49000;   // group play binds no port from it
    mine.server=std::to_string(ip[0])+"."+std::to_string(ip[1])+"."+std::to_string(ip[2])+"."+std::to_string(ip[3]);
    config(mine);   // the production schema decides
    return mine;
}
Session groupJoinSteam(const ci_invite& invite,unsigned door,Session mine) {
    auto v=invite;v.port=uint16_t(door);v.n=1;v.route[0]={CI_LAN,{127,0,0,1}};
    mine.steam=true;return groupJoin(v,0,std::move(mine));
}
}
