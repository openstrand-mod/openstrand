// The server's rules in words (owner_rules.h). Mutants: MUTANT_OWNERRULES_* (owner_rules_test.cpp must fail on each).
#include "owner_rules.h"
#include <algorithm>

namespace launcher::ownerrules {
namespace {
using G=Group;
const std::vector<Choice> OnOff{{"on","on"},{"off","off"}};
Rule choice(const char* key,const char* name,G group,const char* what,std::vector<Choice> choices,const char* warning="") {
    return Rule{key,name,group,what,Kind::Choice,std::move(choices),0,0,"","",warning};
}
Rule number(const char* key,const char* name,G group,const char* what,long long least,long long most,const char* unit,const char* zero="") {
    return Rule{key,name,group,what,Kind::Number,{},least,most,unit,zero,""};
}
std::vector<Rule> build() {
    std::vector<Rule> r;
    // ---- Joining and players
    r.push_back(choice("join","Who may join",G::Joining,"How players come in. Unfinished: open joining is only recorded, so the group's key is still the only way in.",
        {{"invite","by invitation: whoever has the group's key"},{"open","open to anyone (recorded only: the key is still needed)"}}));
    r.push_back(number("players","Most players",G::Joining,"How many player accounts this server takes. 1 makes it a personal archive.",1,65536,"players"));
    r.push_back(choice("identity","Player keys",G::Joining,"Whether players are told apart by the key their launcher made. With keys nobody can act in another player's name.",
        {{"none","no keys: whoever has the group's key can act as any player (friends only)"},{"keys","keys: a player is the key their launcher made"}}));
    r.push_back(number("new_accounts","New accounts per address",G::Joining,"How many accounts one network address may create in the account window. Protects a public server from floods.",0,65536,"accounts","no cap"));
    r.push_back(number("account_window","Account window",G::Joining,"How long the new-account count runs before it starts again.",1,604800,"seconds"));
    r.push_back(number("player_rate","Requests per second",G::Joining,"How many requests a player account may make each second, across all addresses.",0,10000,"requests","no cap"));
    r.push_back(number("player_burst","Request burst",G::Joining,"How many requests a player account may save up for a burst.",1,100000,"requests"));
    // ---- Building and cargo
    r.push_back(choice("build","Whose builds are shared",G::Building,"Which players' builds are handed to the others. What is not shared is held for its builder alone.",
        {{"everyone","everyone's builds are shared"},{"members","only members' builds are shared"},{"nobody","nobody's builds are shared"}}));
    r.push_back(choice("accept_offers","When shared builds reach others",G::Building,"Whether what a player shares goes straight to the others or waits for you.",
        {{"auto","at once"},{"review","after your review (the waiting list)"},{"never","never: offers are kept for their builder"}}));
    r.push_back(number("limit","Objects per player",G::Building,"How many of a player's objects are shared or waiting. Past that they are held for the player.",0,4000,"objects","no limit"));
    r.push_back(choice("withdrawal","When a player takes back what they built",G::Cleanup,"What the others see when a player withdraws what they shared.",
        {{"stay","it stays for the others as a remnant under their name"},{"go","it is removed for everyone"}}));
    r.push_back(choice("offer_builds","Players' default: share what they build",G::Building,"What a player who made no choice has chosen about sharing their builds here.",
        {{"yes","shared"},{"no","kept for the player alone"},{"ask","waits for the player's answer"}}));
    r.push_back(choice("offer_old","Players' default: offer the older strand",G::Building,"Whether a player who made no choice offers the structures their save already holds.",
        {{"yes","offered: their game uploads them one by one"},{"no","not offered"}}));
    r.push_back(choice("order","Which objects come first",G::Building,"When an area holds more objects than a game asks for, which are handed first.",
        {{"newest","the newest first"},{"liked","a friend's, then the most liked"}}));
    r.push_back(number("per_builder","Objects per builder",G::Building,"At most this many objects of one builder of each kind in what a game is handed at once.",0,1000,"objects","no cap"));
    r.push_back(number("spread","Spacing",G::Building,"An object closer than this to one of its kind already handed is left out, so the game does not fail a placement.",0,1000,"metres","off"));
    r.push_back(choice("world","What stands in the world",G::Building,"Whether a game keeps its save's structures or shows only this server's.",
        {{"save","the save's structures stay, the server's are added"},{"server","only the server's stand; the save's are hidden while playing here"}}));
    r.push_back(choice("free_build","Free build",G::Building,"Switches off the game's rules on where a structure may stand.",
        {{"off","the game's usual rules"},{"on","structures can stand anywhere, on each other and inside walls"}}));
    r.push_back(choice("powers","Powers for everyone",G::Building,"Whether everyone can leap far and glide, and give any vehicle giant wheels, jets and wings.",
        {{"jobs","only in the jobs that have them"},{"on","everyone, everywhere outside a run"}}));
    r.push_back(choice("cargo","Shared cargo and vehicles",G::Building,"Whether cargo and vehicles one player leaves lie there for the others.",
        {{"on","shared"},{"off","each player's stay in their own world"}}));
    r.push_back(choice("world_cargo","Shared world cargo",G::Building,"Whether cargo lying in the world (lost and generated cargo, and what MULEs carry) is one set for all players. Needs shared cargo on.",
        {{"on","shared: the first who takes it has it"},{"off","each player's game keeps its own"}}));
    r.push_back(number("mule_restock_minutes","MULE loot restock",G::Building,"Server minutes before a MULE camp's loot is rolled again for the players.",0,43200,"minutes","restocks at once"));
    r.push_back(choice("lockers","Shared lockers",G::Building,"Whether what one player leaves in a facility's locker is there for the others.",
        {{"on","shared: the first who takes it has it, its owner gets a like"},{"off","stays in the player's own world"}}));
    r.push_back(choice("import","Who may import collections",G::Building,"Who may bring in a collection, a shared group of structures.",
        {{"everyone","any player"},{"members","members"},{"owner","only you"},{"nobody","nobody"}}));
    r.push_back(choice("import_cost","Cost of importing",G::Building,"What importing a collection costs. Unfinished: the materials are recorded, but nothing is taken from the player.",
        {{"free","nothing"},{"materials","the materials an imported structure carried are recorded"}}));
    r.push_back(choice("contracts","Strand contracts",G::Building,"Whether a player's strand contracts come first in what their game is handed.",
        {{"on","their structures, signs, locker cases and lost cargo come first"},{"off","kept and listed, but they change no answer"}}));
    r.push_back(choice("footpaths","Walked paths",G::Building,"Whose walked paths the other players' games are shown.",
        {{"everyone","every player's"},{"members","members'"},{"nobody","nobody's: they stay in each player's own world"}}));
    r.push_back(number("footpath_days","Paths fade after",G::Cleanup,"How long a walked path stays before it fades unless it is walked again.",0,365,"days","never fades"));
    // ---- Story, orders and jobs
    r.push_back(choice("story_save","Story save on the server",G::Story,"Whether the host's story save is kept on the server, so the group can start from it. Each player's launcher checks the save before using it.",
        {{"off","no story save is sent or fetched; one already stored is kept"},{"on","the host sends it, the group can start from it"}}));
    r.push_back(choice("group_story","Catching up with the group",G::Story,"Whose story save is kept after a finished order, so whoever was away can go on from there. The others are asked first; nobody's own save is lost.",
        {{"off","nobody's: whoever was away goes on from their own save"},{"owner","only yours"},{"members","marked members' and yours"},{"everyone","any player's"}}));
    r.push_back(choice("story_start","Starting a shared story",G::Story,"Which save a player starts this group's story from.",
        {{"players","each player's own launcher setting"},{"host_first","the host's save the first time, then their own"},{"host_always","the host's newest save at each start"},{"mine","the player's own save"},{"ask","ask the player each time"}}));
    r.push_back(choice("story_cases","Shared story cases",G::Story,"Story cargo: whether players with group orders enabled share cases of story orders already under way.",
        {{"players","each player's own sharing setting applies"},{"off","nobody shares story cases"},{"on","everyone with group orders enabled shares, without a local sharing setting"}}));
    r.push_back(choice("story_finish","Finish story orders",G::Story,"Story cargo: finish independently or wait at each player's own destination.",
        {{"players","each player's own finish setting applies"},{"each","each player finishes independently"},{"together","wait for everyone with the order at their destinations, then hand in"},{"one","one player's hand-in finishes the order for everyone who has it"}}));
    r.push_back(choice("joiner_cargo","Host's cargo for a joining player",G::Story,"A player who joins from the host's save gets a copy of the host's cargo in their game. This decides what is done with it. Anything put aside is kept safe on the server and the player can take it back.",
        {{"ask","ask the player in the game"},{"host","they keep the copy"},{"order","keep story cargo and gear, put the rest aside"},{"merge","put aside what the host already carries"}}));
    r.push_back(choice("joiner_cargo_fallback","When nobody can be asked",G::Story,"What happens to the copy when the player cannot be asked or does not answer in time.",
        {{"host","they keep the copy"},{"order","keep story cargo and gear, put the rest aside"}}));
    r.push_back(choice("joiner_cargo_gear","Gear of a joining player",G::Story,"Whether worn weapons and equipment can be put aside from a joining player's copy.",
        {{"keep","never put aside"},{"aside","may be put aside"}}));
    r.push_back(choice("cargo_undo","Taking used cargo back",G::Building,"Whether a player who used up, recycled, broke or lost a thing of theirs can have it back.",
        {{"on","within a week, once: it waits for them"},{"off","no: what is gone is gone"}}));
    r.push_back(number("joiner_cargo_timeout_seconds","Time to answer the cargo question",G::Story,"How long a joining player has to answer before the fallback is used.",10,600,"seconds"));
    r.push_back(choice("story_lead","Leading story orders",G::Story,"Whether one player leads each main or sub story order. With each nobody is refused: every player plays their own orders and the group is told who is on which.",
        {{"players","each player's own setting applies"},{"each","nobody is refused: every player starts and finishes their own orders"},{"one","one player leads each order; the others' games leave its start and finish to that player and take the outcome from the group"}}));
    r.push_back(choice("cutscene_skip","Skipping cutscenes",G::Story,"How the players who are in the same cutscene skip it.",
        {{"players","each player's own cutscene setting applies"},{"each","everyone skips for themselves: nobody votes"},{"majority","more than half of the players in it must vote to skip; then all skip"},
         {"all","every player in it must vote to skip; then all skip"},{"host","the host decides; more than half decide when the host is not in it"}}));
    r.push_back(choice("cutscene_watch","Watching a friend's cutscene",G::Story,"Whether a story cutscene a friend starts is started in the others' games and brings them to it.",
        {{"players","each player's own setting applies (by default near in a shared story, never in a story of their own)"},{"off","no cutscene starts in anyone else's game and nobody is moved"},
         {"near","players within their distance (120 m by default) are brought; the others keep playing and are told"},{"anywhere","everyone in the same area is brought, from any distance"}}));
    r.push_back(Rule{"play_style","Play style for everyone",G::Story,"Whose group settings count: each player's own, or the host's for everyone who joins with the launcher. Your launcher sets it when you host, unless you turn that off in Group settings.",Kind::Text,{},0,0,"","",""});
    r.push_back(choice("story_early_finish","Finish story orders early",G::Story,"Story cargo: handing in a shared story order with cases missing. Partial deliveries are always possible.",
        {{"players","each player's own early-finish setting applies"},{"allow","as the game allows"},{"ask","only when everyone who has the order agrees (they hold F10)"},{"all","only with every case"}}));
    r.push_back(choice("together","Deliveries made together",G::Story,"Whether players near each other when they deliver an order credit each other.",
        {{"on","each gets likes from the others near"},{"off","deliveries are each player's own"}}));
    r.push_back(choice("board","Delivery board",G::Story,"Whether each player's active orders are shown to the others so they can team up.",
        {{"on","shown"},{"off","hidden"}}));
    r.push_back(choice("jobs","Who may publish jobs",G::Story,"Who publishes jobs (convoys and races) here. Everyone may run them.",
        {{"everyone","any player"},{"members","members"},{"owner","only you"},{"nobody","nobody: no jobs are published"}}));
    r.push_back(choice("job_actions","What jobs may do",G::Story,"The strongest action a job may use.",
        {{"message","messages and markers only"},{"weather","messages, markers and timefall"},{"enemies","timefall and MULE traps"},{"boss","every action, boss traps included"}}));
    r.push_back(choice("job_saves","Jobs that change a save",G::Story,"Whether job actions that change a player's save (a catcher's crater) are allowed.",
        {{"on","allowed"},{"off","refused"}}));
    r.push_back(choice("job_fallback","Boss Battle fallback",G::Story,"Whether a job may stand in a Boss Battle replay in the private room for a boss trap.",
        {{"on","allowed (temporary fallback)"},{"off","off"}}));
    r.push_back(choice("job_board","Job boards and ranks",G::Story,"Whether job boards and ranks are shown.",
        {{"on","shown"},{"off","hidden; runs are kept for their players"}}));
    r.push_back(number("job_events","Events the server starts",G::Story,"Every so many minutes the server announces a world event to sign up for, or invites everyone to one of its jobs or matches. It needs something to play for everyone.",0,120,"minutes","never"));
    r.push_back(number("homes","Homes that stay",G::Story,"How many places each player may build in the Strandbox and leave in this world for good.",0,20,"for each player","none"));
    r.push_back(number("passers","People on the way",G::Story,"So many people walk near each player, on paths that players walked before. They greet, talk and know what goes on.",0,12,"near each player","nobody"));
    r.push_back(choice("ready_world","The world that is ready",G::Story,"Quest lines for the three sides, world events and a place to meet are there from the start, made by OpenStrand. It needs something to play for everyone.",
        {{"on","there from the start"},{"off","only what players make"}}));
    r.push_back(choice("open_play","Something to play for everyone",G::Story,"Whether everyone who joins gets the job finder, jobs and, when they may publish, the Strandbox, without a setting of their own.",
        {{"off","only who turned it on"},{"on","everyone who joins"}}));
    r.push_back(choice("hostile","Hostile mode",G::Story,"Whether runners of a hostile race may shove each other when both opted in. How hard they can hurt each other is the next rule.",
        {{"off","nobody can shove or hurt another player"},{"on","allowed in hostile races"}}));
    r.push_back(choice("hostile_damage","Damage in hostile races",G::Story,"How hard runners of a hostile race can hurt each other. Players see this before they join a hostile race and opt in to it again when it changes.",
        {{"job","as each job says: blood only where its players shoot each other, and everyone is told so before joining"},{"stamina","stamina only: a hit costs stamina at most, never blood or cargo; gunfire at another player does no damage"},{"full","full: gunfire, punches and kicks cost blood (the shove still costs stamina); cargo is never damaged"}}));
    r.push_back(number("hostile_hit_cap","Most blood one hit takes",G::Story,"Where players can shoot each other, the most blood one hit takes from a player.",1,1000,"blood"));
    r.push_back(number("hostile_round_blood","Blood a landed round takes",G::Story,"Where players can shoot each other, the blood each round that hits takes, whatever the weapon (0: what the weapon takes). Within the hit cap and the per-second budget.",0,1000,"blood"));
    r.push_back(number("hostile_budget","Most blood a second",G::Story,"Where players can shoot each other, the most blood all hits together take from one player in a second.",1,10000,"blood"));
    r.push_back(choice("friendly_fire","Friends in hostile races",G::Story,"Whether friends may shove each other in a hostile race.",
        {{"off","no"},{"on","yes"}}));
    r.push_back(choice("challenges","Who may publish route challenges",G::Story,"Who publishes route challenges. Everyone may run them.",
        {{"everyone","any player"},{"members","members"},{"owner","only you"},{"nobody","nobody"}}));
    r.push_back(choice("rankings","The game's leaderboards",G::Story,"Whether the game's own leaderboards (races, the firing range, ranking orders) rank a player among this server's players.",
        {{"on","on: each player is ranked among the players here"},{"off","off: the game is told no season is open"}},
        "The game can crash with this on."));
    r.push_back(choice("enemies","Shared enemies",G::Story,"Whether enemies one player puts down, camps they alarm and timefall where they stand count for the others.",
        {{"on","shared"},{"off","each player's enemies are their own"}}));
    r.push_back(choice("travel","Travel to another player",G::Story,"Who may travel to another player (player keys are required).",
        {{"everyone","everyone"},{"friends","friends"},{"nobody","nobody"}}));
    r.push_back(number("travel_cases","Cases carried in travel",G::Story,"The most cases a player may carry when they travel.",0,1000,"cases"));
    r.push_back(number("case_absent_seconds","Carried cases of an absent player",G::Story,"How long the cases a player carries stay theirs after they leave. After that they lie where they were, for the others to pick up.",0,2592000,"seconds","they stay theirs"));
    r.push_back(number("travel_cooldown","Time between travels",G::Story,"How long a player waits between travel requests.",10,3600,"seconds"));
    r.push_back(choice("test_mode","Test mode",G::Story,"Starts every player's game in test mode: unlimited materials, stamina and blood. For testing: the game does not play as it should.",
        {{"off","the game plays as usual"},{"on","test mode for everyone here"}},"The game does not play as it should in test mode."));
    // ---- Chat, voice and who is seen
    r.push_back(choice("chat","Text chat",G::Chat,"Whether players can talk here with text chat.",{{"on","on"},{"quick","only the ready lines of the quick chat"},{"off","off"}}));
    r.push_back(choice("voice","Proximity voice",G::Chat,"Whether proximity voice chat is on for players within 30 m. Players opt in under launcher Settings. It is not encrypted.",
        {{"on","on"},{"off","off"}}));
    r.push_back(choice("map","Players on the map",G::Chat,"Whether every player is shown on the others' map, with the pins they put down.",
        {{"on","shown"},{"off","not shown"}}));
    r.push_back(number("near_cap","Players shown near you",G::Chat,"The most players near a player shown to that player at once: friends first, then the nearest.",0,1024,"players","all of them"));
    // ---- Other
    r.push_back(Rule{"characters","Characters players may use",G::Other,"Which characters a player may appear as to the others. Sam is always allowed. A player's own pick is made in their launcher, and only characters proven in game are offered there.",Kind::Text,{},0,0,"","",""});
    r.push_back(choice("stats","Server statistics",G::Other,"Who sees the players' server statistics.",
        {{"everyone","every player sees everyone's"},{"own","each player sees only their own"}}));
    r.push_back(choice("dashboard","Web dashboard",G::Other,"Who may read the server's web dashboard.",
        {{"owner","only you"},{"players","the players"},{"off","nobody: it is off"}}));
#ifdef MUTANT_OWNERRULES_TRIED_WORDS
    for(auto& x:r)if(std::string(x.key)=="cutscene_skip")x.what="Experimental: how the players who are in the same cutscene skip it.";
#endif
#ifdef MUTANT_OWNERRULES_CUTSCENE
    for(auto& x:r)if(std::string(x.key)=="cutscene_skip")x.what="Cutscenes";
#endif
#ifdef MUTANT_OWNERRULES_STORY
    for(auto& x:r)if(std::string(x.key).rfind("story_",0)==0)x.what="Story cargo";
#endif
#ifdef MUTANT_OWNERRULES_CHARACTERS_MISSING
    r.erase(std::remove_if(r.begin(),r.end(),[](const Rule& x){return std::string(x.key)=="characters";}),r.end());
#endif
#ifdef MUTANT_OWNERRULES_FINISH_HOST
    for(auto& x:r)if(std::string(x.key)=="story_finish")x.choices.push_back({"host","the story host hands in"});
#endif
#ifdef MUTANT_OWNERRULES_MISSING
    r.erase(std::remove_if(r.begin(),r.end(),[](const Rule& x){return std::string(x.key)=="chat";}),r.end());
#endif
#ifdef MUTANT_OWNERRULES_CHOICE
    for(auto& x:r)if(std::string(x.key)=="build")x.choices.pop_back();
#endif
#ifdef MUTANT_OWNERRULES_RANGE
    for(auto& x:r)if(std::string(x.key)=="limit")x.most=5000;
#endif
#ifdef MUTANT_OWNERRULES_WARNING
    for(auto& x:r)if(std::string(x.key)=="rankings")x.warning="";
#endif
    return r;
}
}

const std::vector<Rule>& all(){static const std::vector<Rule> r=build();return r;}
const Rule* find(const std::string& key){for(auto& r:all())if(key==r.key)return &r;return nullptr;}
const char* groupName(Group g) {
    switch(g) {
    case Group::Joining:return "Joining and players";
    case Group::Building:return "Building and cargo";
    case Group::Story:return "Story, orders and jobs";
    case Group::Chat:return "Chat, voice and who is seen";
    case Group::Cleanup:return "Cleanup";
    default:return "Other";
    }
}
const std::vector<Group>& groups(){static const std::vector<Group> g{Group::Joining,Group::Building,Group::Story,Group::Chat,Group::Cleanup,Group::Other};return g;}

std::string rangeText(const Rule& r) {
    std::string s=std::to_string(r.least)+" to "+std::to_string(r.most);
    if(r.unit[0])s+=std::string(" ")+r.unit;
    return s;
}
std::string valueWords(const std::string& key,const std::string& value) {
    auto r=find(key);
    if(!r)return value;
    if(r->kind==Kind::Choice) {
        for(auto& c:r->choices)if(value==c.value)return value+": "+c.means;
        return value;
    }
    if(r->kind==Kind::Text&&key=="characters"){
        if(value=="all")return "all: every character that is offered";
        if(value=="recommended")return "recommended: only the recommended characters";
        if(value=="sam")return "sam: nobody changes, everybody appears as Sam";
        return "only these: "+value;}
    if(r->kind==Kind::Text&&key=="play_style"){
        if(value=="players")return "each player's own";
        auto style=value.substr(0,value.find('+'));
        for(auto n:{std::make_pair("story","Story with friends"),std::make_pair("together","Stay together"),std::make_pair("own","Own pace"),std::make_pair("everything","Try everything")})
            if(style==n.first)return std::string("the host's: ")+n.second+(style==value?"":", with changes");
        return value;}
    if(r->kind==Kind::Number) {
        if(r->zero[0]&&(value=="0"||(r->least>0&&value==std::to_string(r->least))))return value+": "+r->zero;
        return value+(r->unit[0]?std::string(" ")+r->unit:std::string());
    }
    return value;
}
std::string valueShort(const std::string& key,const std::string& value) {
    auto r=find(key);
    if(r&&r->kind==Kind::Choice)for(auto& c:r->choices)if(value==c.value)return c.means;
    auto words=valueWords(key,value);
    return words;
}
bool allowed(const std::string& key,const std::string& value) {
    auto r=find(key);
    if(!r)return true;
    if(r->kind==Kind::Choice){for(auto& c:r->choices)if(value==c.value)return true;return false;}
    if(r->kind==Kind::Number) {
        if(value.empty()||value.size()>9||value.find_first_not_of("0123456789")!=std::string::npos)return false;
        long long n=std::stoll(value);
        return n>=r->least&&n<=r->most;
    }
    return true;
}
std::string details(const std::string& key,const std::string& value,const std::string& sentence,const std::string& preset,const std::string& presetValue) {
    auto r=find(key);
    std::string s;
    if(!r) {
        s=key+" = "+value+"\r\n\r\nThis server has a rule this launcher has no words for yet. ";
        if(!sentence.empty())s+="The server says: "+sentence+"\r\n\r\n";
        s+="Type the new value and choose Set rule; the server checks it.";
        if(!presetValue.empty())s+="\r\n\r\nThe "+preset+" preset has it as "+presetValue+".";
        return s;
    }
    s=std::string(r->name)+"  ("+key+")\r\n"+r->what+"\r\n\r\nNow: "+valueWords(key,value);
    if(!sentence.empty())s+="\r\nThe server says: "+sentence;
    if(r->kind==Kind::Text&&key=="characters")s+="\r\n\r\nForms:\r\n  all: every character that is offered (the default)\r\n  recommended: the recommended characters only\r\n  sam: nobody changes; everybody appears as Sam\r\n  a list of keys, such as sam,porter,fragile_suit: those characters (Sam is always allowed)";
    else if(r->kind==Kind::Text)s+="\r\n\r\nValues:\r\n  players: each player's own\r\n  story, together, own or everything: that style for everyone who joins";
    if(r->kind==Kind::Choice){s+="\r\n\r\nValues:";for(auto& c:r->choices)s+="\r\n  "+std::string(c.value)+": "+c.means;}
    else if(r->kind==Kind::Number)s+="\r\n\r\nA number from "+rangeText(*r)+(r->zero[0]?"; the smallest means: "+std::string(r->zero):std::string())+".";
    if(!presetValue.empty())s+="\r\n\r\nThe "+preset+" preset has it as "+valueWords(key,presetValue)+(presetValue==value?" (as now).":".");
    if(r->warning[0])s+="\r\n\r\nWarning: "+std::string(r->warning);
    return s;
}
const char* presetSentence(const std::string& preset) {
    if(preset=="friends")return "Friends: every rule at its usual value: everything is shared at once, joining by the group's key, no limits. For people who know each other.";
    if(preset=="solo")return "Solo archive: one player only; the delivery board, chat, the map, shared cargo, enemies, lockers, walked paths and deliveries made together are off. Your own copy of your strand.";
    if(preset=="public")return "Public: player keys, open joining, only members' builds, reviewed by you, 200 objects each, the newest-first order replaced by most liked, only the server's structures shown, the quick chat but no typed chat, the map off. For strangers.";
    return "";
}
}
