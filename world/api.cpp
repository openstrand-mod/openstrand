#include <functional>
#include "../common/hash.h"
#include "api.h"
#include "voidouts.h"
#include "clearedareas.h"
#include "idtag.h"
#include "storycases.h"
#include "collection.h"
#include "../common/characters.h"
#include <algorithm>
#include <algorithm>
#include <cmath>
#include <cstdlib>
namespace world {
namespace {
using json::Value;
constexpr size_t MaxApiBody=4096;
Reply ok(const Value& v){return Reply{200,v.dump()};}
Reply answer(int status,const std::string& message){
    Value e=Value::object();e.set("status",std::to_string(status));e.set("code",status);e.set("message",message);return Reply{status,e.dump()};}
Reply refuse(int status,const char* code,const std::string& message){return answer(status,message+" ("+code+")");}
bool oneOf(const std::string& s,std::initializer_list<const char*> allowed){for(auto a:allowed)if(s==a)return true;return false;}
[[noreturn]] void bad(const std::string& why){throw std::runtime_error(why);}
}
bool accountKeyText(const std::string& k){
    if(k.empty()||k.size()>MaxKeyBytes)return false;
    for(char c:k)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return false;
    return true;}
std::string settingText(const std::string& key,const std::string& value,size_t players){
#ifdef MUTANT_STORYSAVE_TEXT
    if(key=="story_save"||key=="story_start")return key+" "+value;
#endif
    if(key=="story_save")return value=="on"?"The host's story save is kept here for the group to start from (marked members only, where only members build). The server does not read it.":"No story save is sent or fetched; one already stored is kept.";
    if(key=="group_story")return value=="off"?"Only the host's story save is shared; a player who was away goes on from their own.":
                                 value=="owner"?"After a finished order the host's story save is kept here, so whoever was away can catch up. The server does not read it.":
                                 value=="members"?"After a finished order the story save of any marked member is kept here, so whoever was away can catch up. The server does not read it.":
                                 "After a finished order any player's story save is kept here, so whoever was away can catch up. The server does not read it.";
    if(key=="story_start")return value=="players"?"Each player's launcher chooses how to start a shared story.":value=="host_first"?"Players start from the host's save the first time here, then continue their own.":value=="host_always"?"Players start from the host's newest save at each start.":value=="mine"?"Players continue their own save.":"Each player is asked which save to start from.";
    if(key=="joiner_cargo")return value=="host"?"A player who joins from the host's save keeps the copy of the host's cargo that comes with it.":
        value=="order"?"A player who joins from the host's save keeps the story's cargo and their gear; the rest of the host's cargo copy is put aside for them, kept safe on the server.":
        value=="merge"?"A player who joins from the host's save has the copies of what the host already carries put aside, kept safe on the server; the rest stays.":
        "A player who joins from the host's save is asked in the game what to do with the copy of the host's cargo; nothing is put aside without their answer.";
    if(key=="joiner_cargo_fallback")return value=="order"?"When nobody can be asked or the question times out, the story's cargo and gear are kept and the rest is put aside.":"When nobody can be asked or the question times out, the player keeps the copy.";
    if(key=="joiner_cargo_gear")return value=="aside"?"Worn weapons and equipment can be put aside too.":"Worn weapons and equipment are never put aside.";
    if(key=="cargo_undo")return value=="on"?"Whoever used up, broke or lost a thing can have it back within a week, once.":"What was used up, broken or lost stays gone.";
    if(key=="joiner_cargo_timeout_seconds")return "The question about the host's cargo stays open for "+value+" seconds.";
    if(key=="player_rate")return value=="0"?"No HTTP request rate cap per player account.":"Each player account may make "+value+" HTTP requests per second across all addresses.";
    if(key=="player_burst")return "Each player account may save up to "+value+" HTTP requests for a burst.";
    if(key=="new_accounts")return value=="0"?"No new-account cap per address.":"Each address may create at most "+value+" accounts per account window.";
    if(key=="account_window")return "New-account windows last "+value+" seconds; loopback is exempt by default.";
    if(key=="join")return value=="open"?"Open to anyone (recorded only: the group's key is still the way in).":"By invitation: the group's key is the way in.";
    if(key=="build")return value=="members"?"Only members' builds are shared; what anyone else builds is held for its builder alone.":
                           value=="nobody"?"Nobody's builds are shared: what you build is held for you alone.":"What any player builds here may be shared with the others.";
    if(key=="accept_offers")return value=="review"?"What you share waits for the owner's review before anyone else is handed it.":
                                   value=="never"?"Nothing reaches the others: what you offer is kept for you.":"What you share reaches every player at once.";
    if(key=="limit")return value=="0"?"No limit on how many of your objects are shared.":"At most "+value+" of your objects are shared or waiting; past that they are held for you.";
    if(key=="withdrawal")return value=="stay"?"If you take back what you shared, it stays for the others as a remnant under your name that nobody owns.":
                                "If you take back what you built, it is removed for everyone.";
    if(key=="players")return (value=="1"?std::string("One player only: a personal archive."):value==std::to_string(MaxAccounts)?std::string("Any number of players."):"At most "+value+" players.")+" It has "+std::to_string(players)+" now.";
    if(key=="offer_builds")return value=="no"?"Unless you choose otherwise, what you build here is kept for you alone.":
                                  value=="ask"?"Unless you choose otherwise, what you build here waits for your answer.":"Unless you choose otherwise, what you build here is shared.";
    if(key=="offer_old")return value=="yes"?"Unless you choose otherwise, your older strand may be offered here: a game whose mod has offer_strand on uploads the structures its save already holds.":
                               "Unless you choose otherwise, your older strand is not offered here.";
    if(key=="order")return value=="liked"?"When an area has more objects than a game asks for, a friend's come first, then the most liked.":
                           "When an area has more objects than a game asks for, the newest come first.";
    if(key=="per_builder")return value=="0"?"No cap on how many of one builder's objects a game is handed at once.":
                                 "At most "+value+" objects of one builder of each kind in what a game is handed at once.";
    if(key=="spread")return value=="0"?"Objects are handed however close together they stand.":
                            "An object closer than "+value+" m to one of its kind already handed is left out of that answer.";
    if(key=="near_cap")return value=="0"?"Every player near you is shown to you, however many there are.":
                              "At most "+value+" of the players near you are shown to you at once: your friends first, then the nearest.";
    if(key=="jobs")return value=="everyone"?"Any player may publish jobs (convoys and races) here.":value=="members"?"Only members publish jobs here; everyone may run them.":
                          value=="owner"?"Only the server's owner publishes jobs here; everyone may run them.":"No jobs are published here.";
    if(key=="job_actions")return value=="message"?"Jobs here may show messages and markers only: no weather, no traps.":
                                 value=="weather"?"Jobs here may show messages and bring timefall; no traps.":
                                 value=="enemies"?"Jobs here may bring timefall and MULE traps (camps alarmed, MULEs sent); no boss traps.":
                                 "Jobs here may use every action, boss traps included (a catcher or another boss brought into the open world).";
    if(key=="job_saves")return value=="on"?"Job actions that change the save (a catcher's crater) are allowed.":"Job actions that would change a player's save are refused.";
    if(key=="job_fallback")return value=="on"?"A job may stand in a Boss Battle replay in the private room for a boss trap (the temporary fallback).":
                                  "The private-room Boss Battle fallback for boss traps is off.";
    if(key=="hostile")return value=="on"?"Hostile mode: runners of a hostile race may shove each other, when both opted in. How hard players can hurt each other is the rule hostile_damage.":
                              "Hostile mode is off: nobody can shove or hurt another player.";
    if(key=="hostile_damage")return value=="job"?"Hostile mode, as the job says: where a job lets its players shoot each other, a round that hits costs blood, and whoever chooses it is told so first; in every other hostile race a hit costs stamina at most. Cargo is never damaged by players.":value=="full"?"Hostile mode, full damage: gunfire, punches and kicks between opted-in runners of a hostile race cost blood; the shove still costs stamina. Cargo is never damaged by players.":
                                  "Hostile mode, stamina only: a hit between runners of a hostile race costs stamina at most, never blood or cargo. Gunfire at another player does no damage.";
    if(key=="hostile_hit_cap")return "Where players can shoot each other, one hit takes at most "+value+" of a player's blood.";
    if(key=="hostile_round_blood")return value=="0"?"Where players can shoot each other, a round takes what its weapon takes.":"Where players can shoot each other, each round that hits takes "+value+" blood, whatever the weapon (within the hit cap and the per-second budget).";
    if(key=="hostile_budget")return "Where players can shoot each other, all hits on one player together take at most "+value+" of the player's blood in a second.";
    if(key=="friendly_fire")return value=="on"?"In a hostile race, friends may shove each other too.":"In a hostile race, friends cannot shove each other.";
    if(key=="homes")return value=="0"?"Nothing players build stays in this world.":"What players build may stay here for good: "+(value=="1"?std::string("a home"):value+" homes")+" for each of them.";
    if(key=="ready_world")return value=="on"?"Quest lines, world events and a place to meet are there from the start, made by OpenStrand.":"Only what players make is here to play.";
    if(key=="passers")return value=="0"?"Nobody but players is on the way.":"People walk where players walked, up to "+value+" of them near each player.";
    if(key=="job_events")return value=="0"?"The server never starts something by itself.":"Every "+value+" minutes the server announces a world event to sign up for, or invites everyone to one of its jobs or matches when at least two are here and nobody else asks (with open_play).";
    if(key=="open_play")return value=="on"?"Everyone who joins can look for something to play in the game: this server's jobs and matches, and the Strandbox to make their own when they may publish. No setting is needed.":
                              "Jobs and the Strandbox are on only for players who turned them on in their launcher.";
    if(key=="job_board")return value=="on"?"Job boards and ranks are shown.":"Job boards and ranks are hidden; runs are kept for their players.";
    if(key=="challenges")return value=="members"?"Only members publish route challenges; everyone may run them.":
                                value=="owner"?"Only the server's owner publishes route challenges; everyone may run them.":
                                value=="nobody"?"No route challenges are published here.":"Any player may publish a route challenge for the others to run.";
    if(key=="enemies")return value=="on"?"Enemies one player puts down here, and camps they alarm, are down and alarmed for the others too; timefall where one player stands falls there for the others.":"Each player's enemies are their own.";
    if(key=="cargo")return value=="on"?"Cargo one player sets down here, and the vehicles they leave, lie there for the others until someone takes them.":"Cargo and vehicles stay in the world of whoever left them.";
    if(key=="characters"){characters::Rule r;std::string why;
        if(characters::parseRule(value,r,why))return characters::ruleText(r);
        return "Characters: "+value;}
    if(key=="mule_restock_minutes")return "MULE loot restocks after "+value+" minutes.";
    if(key=="case_absent_seconds")return value=="0"?"Ledger cases stay carried while their porter is absent.":"Ledger cases return to ground after their porter is absent for "+value+" seconds.";
    if(key=="lockers")return value=="on"?"What one player leaves in a facility's shared locker is there for the others; the first who takes it has it, and its owner gets a like.":
                             "What you leave in a shared locker stays in your own world.";
    if(key=="contracts")return value=="on"?"Players you have a strand contract with (made in the game): their structures, signs, locker cases and lost cargo come first in what your game is handed.":
                               "Strand contracts are kept, but what your game is handed does not depend on them.";
    if(key=="rankings")return value=="on"?"The game's leaderboards (races, the firing range, ranking orders) rank you among the players here. Warning: the game can crash with this on.":
                              "The game's leaderboards are off here: no ranking season is open.";
    if(key=="stats")return value=="everyone"?"Players can see each other's server statistics.":"Each player sees only their own server statistics.";
    if(key=="chat")return value=="on"?"Players can talk here with text chat (Y in the game).":value=="quick"?"Players can say the ready lines of the quick chat here (hold X in the game); there is no typed chat.":"Text chat is off on this server.";
    if(key=="dashboard")return value=="players"?"Players may read the web dashboard.":value=="off"?"The web dashboard is off.":"Only the owner may read the web dashboard.";
    if(key=="travel")return value=="nobody"?"Travel to another player is off.":"Travel to another player: "+value+" (player keys required).";
    if(key=="travel_cases")return "Travel allows at most "+value+" carried cases per player.";
    if(key=="travel_cooldown")return "Wait "+value+" seconds between travel requests.";
    if(key=="map")return value=="on"?"Every player here is shown on the others' map, wherever they are, with the pins they put on their map.":"Other players and their map pins are not shown on the map here.";
    if(key=="world")return value=="server"?"Only what is on this server stands in the world here. What your save holds is hidden while you play here, and stays in your save.":
                           "Your save's structures stay in the world here, with this server's added.";
#ifdef MUTANT_STORY_POLICY_TEXT
    if(key.rfind("story_",0)==0)return key+" "+value;
#endif
    if(key=="story_cases")return value=="players"?"Story cargo: each player's own sharing setting applies.":
        value=="off"?"Story cargo: nobody shares story cases.":"Story cargo: every player with group orders enabled shares story cases, without a local sharing setting.";
    if(key=="story_finish")return value=="players"?"Story cargo: each player's own finish style applies.":
        value=="host"?"Story cargo: the story host hands in; friends can choose the host's finished save at their next start. Everyone can still finish independently.":
        value=="together"?"Story cargo: wait for players with the order at their destinations, then hand in together.":
        value=="one"?"Story orders: one player's hand-in finishes the order for everyone who has it.":"Story cargo: each player finishes independently.";
#ifdef MUTANT_STORY_LEAD_TEXT
    if(key=="story_lead")return key+" "+value;
#endif
    if(key=="story_lead")return value=="players"?"Story orders: each player's own setting decides whether one player leads each order.":
        value=="one"?"Story orders: one player leads each main or sub order; the others' games leave its start and completion to that player and take the outcome from the group.":
        "Story orders: nobody is refused; every player starts and finishes their own orders, and the group is told who is on which.";
    if(key=="play_style"){
        if(value=="players")return "Play style: each player's own group settings apply.";
        auto style=value.substr(0,value.find('+'));
        return std::string("Play style: the host's group settings apply to everyone who joins (")+(style=="together"?"Stay together":style=="own"?"Own pace":style=="everything"?"Try everything":"Story with friends")+(value==style?").":", with the host's own changes).");}
    if(key=="story_early_finish")return value=="players"?"Story cargo: each player's own early-finish setting applies.":
        value=="all"?"Story cargo: a story order is finished only with every case; partial deliveries stay possible.":
        value=="ask"?"Story cargo: finishing a story order with cases missing needs the agreement of everyone who has the order.":"Story cargo: everyone may finish a story order with cases missing, as the game allows.";
#ifdef MUTANT_CUTSCENE_TEXT
    if(key=="cutscene_skip")return key+" "+value;
#endif
    if(key=="cutscene_watch")return value=="players"?"Cutscene follow: each player's own setting applies.":
        value=="off"?"Cutscene follow: a friend's cutscene does not start in anyone's game and moves nobody.":
        value=="near"?"Cutscene follow: a friend's cutscene starts and brings only the players near it; the others keep playing.":
        "Cutscene follow: a friend's cutscene starts in every game and brings everyone in the same area.";
    if(key=="cutscene_skip")return value=="players"?"Cutscenes: each player's own skip setting applies.":
        value=="each"?"Cutscenes: every player skips their own; nobody votes.":
        value=="majority"?"Cutscenes: more than half of the players in a cutscene must vote to skip it; then all of them skip.":
        value=="all"?"Cutscenes: every player in a cutscene must vote to skip it; then all of them skip.":
        "Cutscenes: the host decides whether the players in a cutscene skip it (more than half decide if the host is not in it).";
    if(key=="together")return value=="on"?"Deliveries made together: when you deliver an order with other players near you, each of them gets likes from you, and you from them.":
                              "Deliveries are each player's own: nobody is credited for being near.";
    if(key=="board")return value=="on"?"Each player's active orders (destination, cargo count, size class, premium) are shown to the others on the delivery board, so they can team up.":"The delivery board is off: nobody sees the others' orders.";
    if(key=="powers")return value=="on"?"Everyone here can leap far and glide, and any vehicle can grow giant wheels, jets and wings, everywhere outside a run. A run has only what its job gives.":"Huge leaps, jets and wings are only in the jobs that have them.";
    if(key=="free_build")return value=="on"?"Free build: structures can stand anywhere, on each other and inside walls.":"The game's usual rules decide where structures can stand.";
    if(key=="test_mode")return value=="on"?"Test mode: unlimited materials (U), stamina and blood for everyone here. For testing: the game does not play as it should.":
                               "No test mode: the game plays as usual.";
    if(key=="voice")return value=="on"?"Proximity voice chat is on for players within 30 m (opt in under launcher Settings; unencrypted UDP).":
                           "Proximity voice chat is off on this server.";
    if(key=="identity")return value=="keys"?"Players are known by the key their launcher made: nobody signs in, builds or withdraws in another player's name (the traffic is not encrypted).":
                              "No player keys: whoever has the group's key can sign in or act as any player. For friends only.";
    if(key=="import")return value=="nobody"?"Nobody imports collections here.":value=="members"?"Members import collections (shared groups of structures) here; others do not.":
                            value=="owner"?"Only the server's owner imports collections here.":"Any player may import a collection (a shared group of structures) here.";
    if(key=="import_cost")return value=="materials"?"What an imported structure carried in materials is recorded with it (nothing is taken yet).":
                                 "Importing a collection costs nothing.";
    if(key=="world_cargo")return value=="on"?"World cargo is shared when cargo sharing is on.":"World cargo stays in each player's own game.";
    if(key=="footpaths")return value=="nobody"?"The paths you walk stay in your own world.":value=="members"?"The paths members walk show in the other players' worlds; the most walked first.":
                               "The paths players walk show in the other players' worlds; the most walked first.";
    if(key=="footpath_days")return value=="0"?"A walked path never fades.":"A walked path fades after "+value+" days unless it is walked again.";
    return key+" "+value;
}
json::Value World::apiPolicy(int64_t now) const {
    std::lock_guard<std::mutex> g(lock_);
    Value out=Value::object();out.set("format",1);out.set("server",serverId_);out.set("preset",policy_.preset);
    out.set("time",now);out.set("owner",!owner_.empty());   // the server's clock, for a launcher whose clock is off
    out.set("story_finish_host",true);
    out.set("name",name_);                                    // this world's display name ("" none; README "Builder names")
    Value players=Value::object();players.set("count",int64_t(players_.size()));players.set("limit",int64_t(std::min<int64_t>(int64_t(MaxAccounts),policy_.players)));out.set("players",players);
#ifndef MUTANT_API_ONLINE_ALWAYS
    if(onlineKnown_){
#else
    {
#endif
        // Who is connected now: every player counts, at most OnlineNames names are listed, a player without one is not.
        constexpr size_t OnlineNames=64;Value online=Value::object(),names=Value::array();size_t listed=0;
        for(auto& n:online_)if(!n.empty()&&listed<OnlineNames){names.push(n);++listed;}
        online.set("count",int64_t(online_.size()));online.set("names",names);out.set("online",online);}
    auto items=policyItems(policy_),preset=policyItems(presetPolicy(policy_.preset));Value settings=Value::array();
    for(size_t i=0;i<items.size();++i){
        Value s=Value::object();s.set("key",items[i].first);s.set("value",items[i].second);s.set("preset",preset[i].second);
        s.set("text",settingText(items[i].first,items[i].second,players_.size()));settings.push(s);}
    out.set("settings",settings);auto warnings=Value::array();
    if(cases_.liveWorld()>20000)warnings.push("More than 20000 live world cargo cases; claims are still accepted.");
    if(cases_.retiredSize()>200000)warnings.push("More than 200000 retired world cargo ids; claims are still accepted.");
    out.set("warnings",warnings);return out;
}
json::Value World::apiMe(const std::string& key) const {
    std::lock_guard<std::mutex> g(lock_);
    const std::string id=playerId(key);auto found=players_.find(key);const Player* p=found==players_.end()?nullptr:&found->second;
    Value out=Value::object();out.set("format",1);out.set("player",id);out.set("known",p!=nullptr);
    out.set("name",p?p->name:std::string());out.set("member",p&&p->member);
    Value chose=Value::object();chose.set("offer_builds",p?p->offerBuilds:std::string());chose.set("offer_old",p?p->offerOld:std::string());out.set("choices",chose);
    Value applies=Value::object();applies.set("offer_builds",p&&!p->offerBuilds.empty()?p->offerBuilds:policy_.offerBuilds);
    applies.set("offer_old",p&&!p->offerOld.empty()?p->offerOld:policy_.offerOld);out.set("applies",applies);
    int64_t shared=0,waitingYou=0,waitingOwner=0,kept=0,remnants=0,likes=0;std::map<std::string,int64_t> held{{"build",0},{"member",0},{"limit",0}};
    for(auto& o:objects_){
        const Object& ob=o.second;if(ob.creator!=id||!ob.originServer.empty())continue;
        if(ob.remnant){++remnants;continue;}   // a remnant is nobody's: its likes reach no one
        likes+=ob.likes;
        if(ob.share.empty())++shared;else if(ob.share=="kept")++kept;else if(ob.share=="ask")++waitingYou;else if(ob.share=="review")++waitingOwner;else if(ob.share=="held")++held[ob.held];}
    out.set("shared",shared);out.set("waiting_you",waitingYou);out.set("waiting_owner",waitingOwner);
    Value h=Value::object();for(auto& r:held)h.set(r.first,r.second);out.set("held",h);
    out.set("kept",kept);out.set("remnants",remnants);out.set("likes",likes);return out;
}
json::Value World::apiMine(const std::string& key) const {
    std::lock_guard<std::mutex> g(lock_);
    const std::string id=playerId(key);Value list=Value::array();
    for(auto& o:objects_){
        const Object& ob=o.second;
#ifndef MUTANT_API_MINE_OTHERS
        if(ob.creator!=id)continue;
#endif
#ifndef MUTANT_API_MINE_IMPORTS
        if(!ob.originServer.empty())continue;   // its builder id is what the other server says: not his to act on here
#endif
        Value v=Value::object();const std::string type=ob.post.get("t").string();
        v.set("id",ob.id);v.set("type",type);v.set("kind",typeName(type));v.set("area",ob.post.get("q").integer());v.set("updated",ob.updated);v.set("likes",ob.likes);
        std::string state=ob.remnant?"remnant":ob.share.empty()?"shared":ob.share=="kept"?"kept":ob.share=="held"?"held":"waiting";
        v.set("state",state);
        if(ob.share=="ask"||ob.heldAsk)v.set("waiting_for","you");else if(ob.share=="review")v.set("waiting_for","owner");
        if(ob.share=="held"){v.set("held",ob.held);v.set("held_text",heldText(ob.held));}
        if(!ob.collection.empty())v.set("collection",ob.collection);
        list.push(v);}
    Value out=Value::object();out.set("format",1);out.set("player",id);out.set("objects",list);return out;
}
json::Value World::apiPlayers() const {
    auto list=playerList();Value players=Value::array();
    for(auto& i:list){Value v=Value::object();v.set("id",i.id);v.set("name",i.name);v.set("known",i.known);v.set("member",i.member);v.set("banned",i.banned);
        identity::PublicKey k{};v.set("key",identity::keyOf(i.key,k)?identity::shortText(k):std::string());   // a player's key, short; no other account is shown
        v.set("likes",i.likes);
        v.set("offer_builds",i.offerBuilds);v.set("offer_old",i.offerOld);v.set("shared",int64_t(i.shared));v.set("waiting",int64_t(i.pending));
        v.set("kept",int64_t(i.kept));v.set("held",int64_t(i.held));v.set("remnants",int64_t(i.remnants));v.set("imported",int64_t(i.imported));players.push(v);}
    Value out=Value::object();out.set("format",1);out.set("players",players);return out;
}
json::Value World::apiWaiting() const {
    auto list=waiting();Value items=Value::array();
    for(auto& o:list){Value v=Value::object();v.set("id",o.id);v.set("creator",o.creator);v.set("name",o.name);v.set("type",o.type);v.set("kind",typeName(o.type));
        v.set("area",o.area);v.set("updated",o.updated);v.set("held",o.held);v.set("waiting_for",o.forBuilder?"builder":"owner");items.push(v);}
    Value out=Value::object();out.set("format",1);out.set("waiting",items);return out;
}
void World::apiChoices(const std::string& key,const std::string& offerBuilds,const std::string& offerOld,const AccountSource& source){
#ifndef MUTANT_API_STRICT
    if(!oneOf(offerBuilds,{"","yes","no","ask","default"}))bad("offer_builds is yes, no, ask or default");
    if(!oneOf(offerOld,{"","yes","no","default"}))bad("offer_old is yes, no or default");
#endif
    if(offerBuilds.empty()&&offerOld.empty())bad("nothing chosen (offer_builds, offer_old)");
    std::lock_guard<std::mutex> g(lock_);
    auto found=players_.find(key);
    if(found==players_.end()){
        // A new account, as at a sign-in: within the hard cap and the policy's number of players.
#ifndef MUTANT_API_CHOICES_ROOM
        size_t room=std::min(MaxAccounts,size_t(policy_.players));
        if(players_.size()>=room){note("choices refused: world is full ("+std::to_string(room)+" players)");bad("this world has all its players");}
#endif
        admitAccount(source);
        Player p;p.colour=colours::assigned(players_.size());p.key=key;p.id=playerId(key);p.name="Porter";found=players_.emplace(key,p).first;note("new player "+p.id+" (choices from the launcher)");}
    Player& p=found->second;
    if(!offerBuilds.empty())p.offerBuilds=offerBuilds=="default"?"":offerBuilds;
    if(!offerOld.empty())p.offerOld=offerOld=="default"?"":offerOld;
    dirty_=true;++changes_;note("choices of "+p.id+": offer_builds "+(p.offerBuilds.empty()?"(server)":p.offerBuilds)+", offer_old "+(p.offerOld.empty()?"(server)":p.offerOld));
}
// ---- Who a player sees (README, "How many players one player sees") ---------------------------------------------
// A list entry: a short key "a1b2 c3d4 e5f6 a7b8" is the one player of this world whose key begins so; anything else is
// an account key as the API takes it. The caller holds the lock.
std::string World::friendEntry(const std::string& key,const std::string& entry) const {
    std::string e=entry;for(auto& c:e)if(c>='A'&&c<='F')c=char(c-'A'+'a');
    if(e.size()==19&&e[4]==' '&&e[9]==' '&&e[14]==' '){
        std::string found;
        for(auto& p:players_){
            identity::PublicKey k{};if(!identity::keyOf(p.first,k)||identity::shortText(k)!=e)continue;
            if(!found.empty())bad("two players of this world have keys that begin "+e+": name the whole key");
            found=p.first;}
        if(found.empty())bad("no player of this world has the key "+e);
        e=found;}
    else if(!accountKeyText(e))bad("a friend is a player's account key (ed25519- and 64 hex digits) or the short form of their key (a1b2 c3d4 e5f6 a7b8)");
    if(e==key)bad("a player is not their own friend");
    return e;}
json::Value World::apiFriends(const std::string& key) const {
    std::lock_guard<std::mutex> g(lock_);
    auto found=players_.find(key);const Player* p=found==players_.end()?nullptr:&found->second;
    Value out=Value::object();out.set("format",1);out.set("player",playerId(key));out.set("known",p!=nullptr);
    out.set("show_others",p?p->showOthers:std::string());
    Value list=Value::array();
    if(p)for(auto& f:p->friends){
        Value v=Value::object();v.set("key",f);v.set("id",playerId(f));identity::PublicKey k{};v.set("short",identity::keyOf(f,k)?identity::shortText(k):std::string());
        auto them=players_.find(f);v.set("known",them!=players_.end());v.set("name",them!=players_.end()?them->second.name:std::string());list.push(v);}
    out.set("friends",list);return out;
}
json::Value World::apiContracts(const std::string& key) const {
    std::lock_guard<std::mutex> g(lock_);
    auto found=players_.find(key);const Player* p=found==players_.end()?nullptr:&found->second;
    Value out=Value::object();out.set("format",1);out.set("player",playerId(key));out.set("known",p!=nullptr);
    out.set("on",policy_.contracts=="on");out.set("most",int64_t(contracts::PerPlayer));
    Value list=Value::array();
    if(p)for(auto& e:contracts_.of(p->id)){
        Value v=Value::object();v.set("id",e.id);const Player* them=playerById(e.id);v.set("name",them?them->name:std::string());v.set("since",e.since);list.push(v);}
    out.set("contracts",list);return out;
}
void World::apiSetFriends(const std::string& key,const std::vector<std::string>& add,const std::vector<std::string>& remove,const std::string& show,const AccountSource& source){
    if(!oneOf(show,{"","everyone","friends","nobody","default"}))bad("show_others is everyone, friends, nobody or default");
    if(add.empty()&&remove.empty()&&show.empty())bad("nothing chosen (add, remove, show_others)");
    if(add.size()+remove.size()>MaxFriends)bad("at most "+std::to_string(MaxFriends)+" friends");
    std::lock_guard<std::mutex> g(lock_);
    std::set<std::string> adding;for(auto& a:add)adding.insert(friendEntry(key,a));
    auto found=players_.find(key);
    std::set<std::string> next=found==players_.end()?std::set<std::string>{}:found->second.friends;
    for(auto& r:remove){
        std::string e=r;for(auto& c:e)if(c>='A'&&c<='F')c=char(c-'A'+'a');
        if(e.size()==19&&e[4]==' '&&e[9]==' '&&e[14]==' '){
            for(auto it=next.begin();it!=next.end();){identity::PublicKey k{};if(identity::keyOf(*it,k)&&identity::shortText(k)==e)it=next.erase(it);else ++it;}}
        else if(accountKeyText(e))next.erase(e);
        else bad("remove: an account key or the short form of a key");}
    next.insert(adding.begin(),adding.end());
    if(next.size()>MaxFriends)bad("at most "+std::to_string(MaxFriends)+" friends");
    if(found==players_.end()){
        size_t room=std::min(MaxAccounts,size_t(policy_.players));
        if(players_.size()>=room){note("friends refused: world is full ("+std::to_string(room)+" players)");bad("this world has all its players");}
        admitAccount(source);
        Player p;p.colour=colours::assigned(players_.size());p.key=key;p.id=playerId(key);p.name="Porter";found=players_.emplace(key,p).first;note("new player "+p.id+" (friends from the launcher)");}
    Player& p=found->second;p.friends=std::move(next);
    if(!show.empty())p.showOthers=show=="default"?"":show;
    dirty_=true;++changes_;note("friends of "+p.id+": "+std::to_string(p.friends.size())+", show_others "+(p.showOthers.empty()?"(their game's)":p.showOthers));
}
Reply World::worldIds(const std::string& token,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_WORLDIDS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    Value out=Value::object(),list=Value::array();out.set("format",1);out.set("server",serverId_);out.set("world",policy_.world);out.set("wait_ms",timers().worldIdsWaitMs);
    for(auto& o:objects_){
#ifndef MUTANT_WORLDIDS_ALL
        if(idtag::carries(serverId_,o.first))continue;
#endif
#ifndef MUTANT_WORLDIDS_UNSERVED
        if(!me||!servedTo(o.second,me->id))continue;
#endif
        list.push(o.first);}
    out.set("untagged",list);return ok(out);
}
Reply World::built(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_BUILT_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    // `since` as notices takes it: this process's epoch and a stamp; anything else, or a stamp older than the removed
    // objects remembered, reads everything again.
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_&&n>=goneFloor_){after=n;full=false;}}
#ifdef MUTANT_BUILT_SINCE
    full=true;
#endif
    // The kinds the game's construction manager makes (world.cpp TypeNames): not roads, signs, cairns, bikes or mushrooms.
    const std::string& Kinds=BuiltKinds;
    Value list=Value::array(),removed=Value::array();bool more=false;
    // A full read walks every object; a read of what changed walks only the objects stamped since (byStamp_).
    auto each=[&](const Object& ob){
        const std::string& t=ob.post.get("t").string();
        if(t.size()!=1||Kinds.find(t[0])==std::string::npos)return;
#ifndef MUTANT_BUILT_OWN
        if(ob.creator==myId)return;   // his own: his game built it
#endif
        if(!full&&ob.stamp<=after)return;
#ifndef MUTANT_BUILT_UNSERVED
        if(!servedTo(ob,myId)){if(!full)removed.push(ob.id);return;}   // held, kept or waiting now: gone from his world
#endif
        if(list.items().size()>=BuiltFullMax){more=true;return;}
        Value row=objectResponse(ob);
#ifndef MUTANT_SOCIAL_NAME
        std::string builder=ob.name;
        if(!ob.originServer.empty())builder=builderLabel(ob.originName.empty()?"Porter":ob.originName,homeLocked(ob.originServer,ob.home));
        else if(auto* p=playerById(ob.creator))builder=ob.collection.empty()?p->name:builderLabel(p->name,CollectionHome);
        row.set("builder_name",builder.empty()?"Porter":builder);
#endif
        if(ob.post.get("said").integer()==1)row.set("said",1);   // its id is the game's own online service's, not this server's (builtSay)
        list.push(row);};
    if(full)for(auto& o:objects_)each(o.second);
    else changedSince(after,each);
    if(!full)for(auto& d:gone_)if(d.second>after)removed.push(d.first);
    Value out=Value::object();out.set("format",1);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("wait_ms",timers().builtWaitMs);out.set("objects",list);out.set("removed",removed);out.set("more",more);
    return ok(out);
}
// What a game that uploads nothing here has built, said by its mod (world.h builtSay). `said` in the stored body tells it from an upload: only such an object is
// listed or taken down by this call, so a player who comes back in ordinary group play finds what his game uploaded untouched.
Reply World::builtSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* found=chatPlayer(token,now);
    if(!found)return noticeTokenRefused();
    const Player me=*found;
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"built","not JSON");}
    const auto& objects=d.get("objects").items();const auto& gone=d.get("gone").items();
    if(d.get("format").integer()!=1||objects.size()>BuiltSayMax||gone.size()>BuiltSayMax)return refuse(400,"built","format 1, at most "+std::to_string(BuiltSayMax)+" objects and as many gone");
    Value taken=Value::array(),refused=Value::array();
    for(auto& o:objects){
        const std::string id=o.isObject()?o.get("id").string():std::string(),type=o.isObject()?o.get("t").string():std::string();
        if(!gameIdText(id,type)||BuiltKinds.find(type[0])==std::string::npos){refused.push(id);continue;}
        Value post=Value::object();   // only what a copy is made from: no materials, no text, nobody else's account
        for(const char* k:{"id","t","st","px","py","pz","rx","ry","rz","exp","q"})if(o.has(k))post.set(k,o.get(k));
        for(const char* k:{"ri","bi"})if(o.get(k).isObject())post.set(k,o.get(k));
        const bool known=objects_.count(id)!=0;
        if(gateway(me,"createObject",post,now).status!=200){refused.push(id);continue;}
        if(!known)objects_.at(id).post.set("said",1);
        taken.push(id);}
    for(auto& v:gone){
        const std::string id=v.isString()?v.string():std::string();auto at=objects_.find(id);
#ifndef MUTANT_BUILT_SAY_ANY
        if(at==objects_.end()||at->second.creator!=me.id||at->second.post.get("said").integer()!=1)continue;
#else
        if(at==objects_.end())continue;
#endif
        Value in=Value::object();in.set("id",id);gateway(me,"deleteObject",in,now);}
    Value mine=Value::array();
    if(d.get("list").boolean(false))for(auto& [id,o]:objects_)
#ifndef MUTANT_BUILT_SAY_UPLOADS
        if(o.creator==me.id&&o.originServer.empty()&&!o.remnant&&o.post.get("said").integer()==1){
#else
        if(o.creator==me.id&&o.originServer.empty()&&!o.remnant){
#endif
            Value row=Value::object();row.set("id",id);Value at=Value::array();for(const char* k:{"px","py","pz"})at.push(o.post.get(k).integer());row.set("l",at);row.set("exp",o.post.get("exp").integer());mine.push(row);}
    Value out=Value::object();out.set("format",1);out.set("taken",taken);out.set("refused",refused);out.set("mine",mine);
    return ok(out);
}
// Signs, at once (README "Signs, at once"): what built does, for the signs it leaves out. A sign is listed again when
// it is liked (sendLike touches it), so the others' games show its likes.
Reply World::signs(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_SIGNS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
#ifndef MUTANT_SIGNS_SINCE
        if(digits&&n<=stamps_&&n>=goneFloor_){after=n;full=false;}
#endif
    }
    Value list=Value::array(),removed=Value::array();bool more=false;
    auto each=[&](const Object& ob){
#ifndef MUTANT_SIGNS_KINDS
        if(ob.post.get("t").string()!="t")return;   // structures are built's
#endif
#ifndef MUTANT_SIGNS_OWN
        if(ob.creator==myId)return;                 // his own: his game put it up
#endif
        if(!full&&ob.stamp<=after)return;
#ifndef MUTANT_SIGNS_UNSERVED
        if(!servedTo(ob,myId)){if(!full)removed.push(ob.id);return;}   // held, kept or waiting now: gone from his world
#endif
        if(list.items().size()>=SignsFullMax){more=true;return;}
        list.push(objectResponse(ob));};
    if(full)for(auto& o:objects_)each(o.second);
    else changedSince(after,each);
    // Removed ids of every kind: a game takes down only the signs it holds under that id.
    if(!full)for(auto& d:gone_)if(d.second>after)removed.push(d.first);
    Value out=Value::object();out.set("format",1);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("wait_ms",timers().signsWaitMs);out.set("signs",list);out.set("removed",removed);out.set("more",more);
    return ok(out);
}
Reply World::eventSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"event","not JSON");}
    const std::string kind=d.get("kind").string();
    if(!oneOf(kind,{"mule","camp","gazer","level","rain","order","unit","caseready","finishask","finishvote","replay","bosslife","supply","voidout","cleared","wear","cutscene","timer","cutplan","step","fact","orderdone","orderclaim","orderhide","setting","subtitle","titleflow"})||!d.get("key").isInt()||!d.get("value").isInt()||d.get("value").integer()<0||
        d.get("value").integer()>(storycases::finishKind(kind)?storycases::NonceMax:kind=="fact"?storyfacts::ValueMax:1000))
        return refuse(400,"event","kind mule, camp, gazer, level, rain, order, unit, caseready, finishask, finishvote, replay, bosslife, supply, voidout, cleared, wear, cutscene, timer, cutplan, step, fact, orderdone, orderclaim, orderhide, setting, subtitle or titleflow, an integer key, a value 0..1000 (a fact: 0..1000000)");
    const int64_t key=d.get("key").integer(),value=d.get("value").integer();
    // An order taken together (README, "Orders taken together"): kept per party, with where it was taken and what a
    // unit's hand-in left in its row; the rule `cargo` decides.
    int64_t party=0;std::vector<double> place,data;std::string orderName,orderCategory;int64_t orderNumber=0;   // caseready's order text (mod/ordernames.h)
    if(orderKind(kind)){
#ifndef MUTANT_EVENTS_ORDERS_RULE
        if(policy_.cargo!="on")return refuse(403,"orders-off","orders are each player's own on this server");
#endif
        party=d.get("party").integer();
        if(kind=="caseready"){
#ifndef MUTANT_STORY_FINISH_DATA
            if(key<1||uint64_t(key)>0xffffffffull||value>2||!d.get("serial").isInt()||d.get("serial").integer()<1||
                (d.get("place").kind()!=Value::Null&&(!d.get("place").isArray()||!d.get("place").items().empty()))||
                (d.get("data").kind()!=Value::Null&&(!d.get("data").isArray()||!d.get("data").items().empty())))return refuse(400,"story-ready","a mission, state 0..2 and positive sequence are needed");
#endif
            // The order's displayed number, category and name as the announcing mod read them (optional; the server
            // keeps what the mod reports and never reads a game itself).
            const Value& nv=d.get("number");
            if(nv.kind()!=Value::Null){if(!nv.isInt()||nv.integer()<0||nv.integer()>1000000000)return refuse(400,"story-ready","the order number is 0..1000000000");orderNumber=nv.integer();}
            const Value& cv=d.get("category");
            if(cv.kind()!=Value::Null){
                if(!cv.isString()||!oneOf(cv.string(),{"main","sub","standard_delivery","standard_collection","race","firing_range","unknown"}))
                    return refuse(400,"story-ready","the order category is main, sub, standard_delivery, standard_collection, race or firing_range");
                orderCategory=cv.string();}
            const Value& nm=d.get("name");
            if(nm.kind()!=Value::Null){
                if(!nm.isString()||nm.string().size()>128)return refuse(400,"story-ready","the order name is at most 128 bytes");
                for(unsigned char c:nm.string())if(c<0x20||c==0x7f)return refuse(400,"story-ready","the order name holds a control character");
                orderName=nm.string();}
#ifndef MUTANT_STORY_FINISH_PLAYER
            party=supplyParty(me->id);
#else
            party=1;
#endif
        }
        const bool finishing=storycases::finishKind(kind);
        if(finishing)
#ifndef MUTANT_EARLY_SERVER_PLAYER
            party=supplyParty(me->id);
#else
            party=1;
#endif

#ifndef MUTANT_STORYCASES_LIFECYCLE
        if((kind=="order"||kind=="unit")&&storycases::reserved(party))return refuse(400,"story-party","a party of an order is a number below 2^52 (the larger ones are reserved)");
#endif
        if((kind!="caseready"&&!finishing&&!d.get("party").isInt())||party<1||party>MaxParty||(kind=="order"&&(value<1||value>3))||(kind=="unit"&&value!=1))
            return refuse(400,"event","an order needs a party 1..2^53-1 and a value 1 (start), 2 (success) or 3 (fail); a unit the value 1");
        auto numbers=[&](const char* k,std::vector<double>& out,size_t most,double bound){
            const Value& v=d.get(k);if(v.kind()==json::Value::Null)return true;
            if(v.kind()!=json::Value::Array||v.items().size()>most)return false;
            for(auto& x:v.items()){if(!x.isInt()&&x.kind()!=json::Value::Real)return false;const double n=x.real();if(!std::isfinite(n)||std::fabs(n)>bound)return false;out.push_back(n);}
            return true;};
        if(!numbers("place",place,3,1e7)||(!place.empty()&&place.size()!=3)||!numbers("data",data,kind=="finishask"?storycases::AskUnitsMax:EventDataMax,finishing?double(storycases::NonceMax):1e10))
            return refuse(400,"event","place is three numbers; data is bounded by the event kind");
#ifndef MUTANT_EARLY_SERVER_DATA
        if(finishing&&(!storycases::finishValid(kind,key,value,place,data)||!d.get("serial").isInt()||d.get("serial").integer()<1))
            return refuse(400,"story-early","a mission, a whole number 0 or above, the unit numbers or the asking player, and a positive sequence are needed");
#endif
    }
    // What a player put into a structure (README, "Materials and repairs on shared structures"): his own entry per
    // structure (the party is his number, not the game's), six material and six repair counts; shared while what he
    // puts into pavers would be (contributes).
    if(kind=="supply"){
#ifndef MUTANT_EVENTS_SUPPLY_RULE
        if(!contributes(*me))return refuse(403,"supply-off","what you put into structures is not shared on this server");
#endif
        const Value& v=d.get("data");
        if(v.kind()!=json::Value::Array||v.items().size()!=SupplyCounts)return refuse(400,"event","supply data is twelve counts");
        for(auto& x:v.items()){if(!x.isInt()||x.integer()<0||x.integer()>SupplyCountMost)return refuse(400,"event","supply counts are whole numbers 0..1000000");data.push_back(double(x.integer()));}
        party=supplyParty(me->id);
    }
    // A structure's durability as one game reads it (README "Timefall wear kept in step"): his own entry per structure
    // (the party is his number), the durability and whether he built it; shared as what he puts into it is.
    if(kind=="wear"){
#ifndef MUTANT_EVENTS_WEAR_RULE
        if(!contributes(*me))return refuse(403,"wear-off","structures are each player's own on this server");
#endif
        const Value& v=d.get("data");
#ifndef MUTANT_EVENTS_WEAR_DATA
        if(v.kind()!=json::Value::Array||v.items().size()!=2)return refuse(400,"event","wear data is a durability and 0 or 1");
        const Value& dur=v.items()[0];const Value& b=v.items()[1];
        if((!dur.isInt()&&dur.kind()!=json::Value::Real)||!std::isfinite(dur.real())||dur.real()<0||dur.real()>WearMost||!b.isInt()||(b.integer()!=0&&b.integer()!=1))
            return refuse(400,"event","wear data is a durability 0..10000000 and 0 or 1");
#endif
        for(auto& x:v.items())data.push_back(x.real(0));
        party=supplyParty(me->id);
    }
    // A mission event timer as one game reads it (README "Order timers kept in step"): his own entry per timer (key: mission
    // and timer id) and player (the party is his number); the state plus one in value, the timer id, limit, elapsed and display
    // in data. Shared as the rule `cargo` shares orders.
    if(kind=="timer"){
#ifndef MUTANT_TIMER_RULE
        if(policy_.cargo!="on")return refuse(403,"timers-off","order timers are each player's own on this server");
#endif
        const Value& v=d.get("data");
#ifndef MUTANT_TIMER_DATA
        if(key<1||key>=(int64_t(1)<<52)||value>4||v.kind()!=json::Value::Array||v.items().size()!=4)return refuse(400,"timer","a key, a state 0..4 and four numbers (timer id, limit, elapsed, display) are needed");
        auto real=[](const Value& x){return (x.isInt()||x.kind()==json::Value::Real)&&std::isfinite(x.real())&&x.real()>=0&&x.real()<=TimerMost;};
        auto whole=[](const Value& x,int64_t most){return x.isInt()&&x.integer()>=0&&x.integer()<=most;};
        if(!whole(v.items()[0],TimerIdMost)||!real(v.items()[1])||!real(v.items()[2])||!whole(v.items()[3],2))return refuse(400,"timer","a key, a state 0..4 and four numbers (timer id, limit, elapsed, display) are needed");
#else
        if(v.kind()!=json::Value::Array||v.items().size()!=4)return refuse(400,"timer","four numbers are needed");
#endif
#ifndef MUTANT_TIMER_KEY
        if(v.items()[0].integer()!=(key&TimerIdMost))return refuse(400,"timer","the timer id is the low 20 bits of the key");
#endif
        for(auto& x:v.items())data.push_back(x.real(0));
#ifndef MUTANT_TIMER_PARTY
        party=supplyParty(me->id);
#else
        party=0;
#endif
#ifndef MUTANT_TIMER_FLOOD
        auto& says=timerSays_[me->id];while(!says.empty()&&now-says.front()>=TimerSayWindowSeconds)says.pop_front();
        if(says.size()>=TimerBurst)return refuse(429,"timer-flood","you say timer states too fast");
        says.push_back(now);
#endif
    }
    // The small story kinds (world/orderflags.h, docs/reference/server-api.md): an order's completion claim and hide state, a
    // setting the games compare, a subtitle line. The first two follow the rule `cargo` (orders); each is one entry per player.
    std::string text,speaker;
    if(kind=="orderclaim"||kind=="orderhide"){
#ifndef MUTANT_ORDERFLAGS_RULE
        if(policy_.cargo!="on")return refuse(403,"orderflags-off","order claims are not shared on this server (the rule cargo is off)");
#endif
#ifndef MUTANT_ORDERFLAGS_DATA
        if(!orderflags::missionKey(key)||value>1)return refuse(400,kind.c_str(),"a mission id and the value 0 or 1 are needed");
#endif
        party=supplyParty(me->id);
#ifndef MUTANT_ORDERFLAGS_FLOOD
        auto& says=flagSays_[me->id];while(!says.empty()&&now-says.front()>=orderflags::SayWindowSeconds)says.pop_front();
        if(says.size()>=(kind=="orderclaim"?orderflags::ClaimBurst:orderflags::HideBurst))return refuse(429,"orderflag-flood","you say order flags too fast");
        says.push_back(now);
#endif
    }
    if(kind=="setting"){
#ifndef MUTANT_ORDERFLAGS_DATA
        if(key<1||key>orderflags::SettingIdMost||value>orderflags::SettingValueMost)return refuse(400,"setting","a setting id 1..15 and a value 0..1000 are needed");
#endif
        party=supplyParty(me->id);
#ifndef MUTANT_ORDERFLAGS_FLOOD
        auto& says=settingSays_[me->id];while(!says.empty()&&now-says.front()>=orderflags::SayWindowSeconds)says.pop_front();
        if(says.size()>=orderflags::SettingBurst)return refuse(429,"setting-flood","you say settings too fast");
        says.push_back(now);
#endif
    }
    if(kind=="subtitle"){
        text=d.get("text").string();speaker=d.get("speaker").string();
        const Value& v=d.get("data");
#ifndef MUTANT_ORDERFLAGS_DATA
        if(key<1||key>orderflags::SubtitleKeyMost||value>1)return refuse(400,"subtitle","a line key and the value 0 or 1 are needed");
        if(value==1){
            if(text.empty()||!orderflags::text(text,orderflags::SubtitleTextMost)||!orderflags::text(speaker,orderflags::SubtitleSpeakerMost))
                return refuse(400,"subtitle","a text of 1..320 bytes and a speaker of at most 64 bytes, as UTF-8 without control characters, are needed");
            auto word=[](const Value& x,int64_t most){return x.isInt()&&x.integer()>=0&&x.integer()<=most;};
            if(v.kind()!=json::Value::Array||v.items().size()!=4||!word(v.items()[0],3)||!word(v.items()[1],orderflags::SubtitleWordMost)||!word(v.items()[2],orderflags::SubtitleWordMost)||!word(v.items()[3],2))
                return refuse(400,"subtitle","four whole numbers (kind 0..3, two request words, mode 0..2) are needed");
            for(auto& x:v.items())data.push_back(double(x.integer()));
        }else{text.clear();speaker.clear();}
#endif
        party=supplyParty(me->id);
#ifndef MUTANT_ORDERFLAGS_FLOOD
        auto& says=subtitleSays_[me->id];while(!says.empty()&&now-says.front()>=orderflags::SayWindowSeconds)says.pop_front();
        if(says.size()>=orderflags::SubtitleBurst)return refuse(429,"subtitle-flood","you say subtitles too fast");
        says.push_back(now);
#endif
    }
    // Shared-story title flow (B9, world/orderflags.h, docs/reference/features/title-flow.md): synchronized New Game and
    // Continue/Load gating on the title screen. Gated by story_save=on and cargo=on; when the server has an owner, only
    // the owner may post leader phases (StartNewGame, GateLoad, AllowLoad). One entry per (session key, player).
    if(kind=="titleflow"){
#ifndef MUTANT_TITLEFLOW_RULE
        if(policy_.storySave!="on"||policy_.cargo!="on")return refuse(403,"titleflow-off","shared title flow is off on this server (story_save and cargo must be on)");
#endif
        const Value& v=d.get("data");
        if(v.kind()!=json::Value::Array||v.items().size()!=4)return refuse(400,"titleflow","a session key, phase 0..5 and four whole numbers [nonce, difficulty, save_type, save_index] are needed");
        for(auto& x:v.items()){if(!x.isInt())return refuse(400,"titleflow","titleflow data must be four whole numbers");data.push_back(double(x.integer()));}
#ifndef MUTANT_TITLEFLOW_DATA
        if(!orderflags::titleValid(key,value,data))return refuse(400,"titleflow","a bounded session key, phase 0..5 and valid [nonce, difficulty, save_type, save_index] are needed");
#endif
        const bool leader=isHostLocked(me->key);
#ifndef MUTANT_TITLEFLOW_LEADER
        if(hasHostLocked()&&orderflags::titleLeaderPhase(value)&&!leader)return refuse(403,"titleflow-leader","only the server host may start or gate the group from the title screen");
#endif
#ifndef MUTANT_TITLEFLOW_PARTY
        party=supplyParty(me->id);
#else
        party=d.get("party").isInt()?d.get("party").integer():supplyParty(me->id);
#endif
#ifndef MUTANT_TITLEFLOW_FLOOD
        auto& says=titleSays_[me->id];while(!says.empty()&&now-says.front()>=orderflags::SayWindowSeconds)says.pop_front();
        if(says.size()>=orderflags::TitleBurst)return refuse(429,"titleflow-flood","you say title flow states too fast");
        says.push_back(now);
#endif
    }
    // A story cutscene plan (mod/cutfollow.h): the leader's cutscene row, how it started and where he stands; the others' games
    // start the same cutscene. The rules `cutscene_skip` (each: every player has his own cutscenes) and `cutscene_watch` (off) decide. In the
    // area number, area+20000 says the leader's move guard held (a private room); a plan stays valid as before and is passed on as it came.
    // A fifth number, when there is one, is the scene's transition integer as the leader's game set it (1..1000000): the others set
    // it before the scene starts (mod/cutfollow.h transitionFact).
    if(kind=="cutplan"){
#ifndef MUTANT_CUTPLAN_RULE
        if(policy_.cutsceneSkip=="each")return refuse(403,"cutplan-off","cutscenes are each player's own on this server");
#endif
#ifndef MUTANT_CUTWATCH_RULE
        if(policy_.cutsceneWatch=="off")return refuse(403,"cutplan-off","a friend's cutscene starts nobody's game on this server (cutscene_watch off)");
#endif
        const Value& v=d.get("data");
#ifndef MUTANT_CUTPLAN_DATA
        auto real=[](const Value& x){return (x.isInt()||x.kind()==json::Value::Real)&&std::isfinite(x.real())&&std::fabs(x.real())<=CutPlanMost;};
        if(key<1||key>=(int64_t(1)<<52)||value<1||value>5||v.kind()!=json::Value::Array||(v.items().size()!=4&&v.items().size()!=5))return refuse(400,"cutplan","a key, a state 1..5 and four numbers (area, x, y, z) are needed, and at most a fifth (the transition)");
        for(auto& x:v.items())if(!real(x))return refuse(400,"cutplan","a key, a state 1..5 and four numbers (area, x, y, z) are needed, and at most a fifth (the transition)");
        if(!v.items()[0].isInt()||v.items()[0].integer()<-1||v.items()[0].integer()>32000)return refuse(400,"cutplan","the area is a whole number -1..32000");
#ifndef MUTANT_CUTPLAN_TRANSITION
        if(v.items().size()==5&&(!v.items()[4].isInt()||v.items()[4].integer()<1||v.items()[4].integer()>1000000))return refuse(400,"cutplan","the transition is a whole number 1..1000000");
#endif
#else
        if(v.kind()!=json::Value::Array||v.items().size()!=4)return refuse(400,"cutplan","four numbers are needed");
#endif
        for(auto& x:v.items())data.push_back(x.real(0));
        party=supplyParty(me->id);
#ifndef MUTANT_CUTPLAN_FLOOD
        auto& says=cutplanSays_[me->id];while(!says.empty()&&now-says.front()>=CutPlanWindowSeconds)says.pop_front();
        if(says.size()>=CutPlanBurst)return refuse(429,"cutplan-flood","you say cutscene plans too fast");
        says.push_back(now);
#endif
    }
    // A step of the mission graph as one game ran it (mod/missionsteps.h): the mission and the message hash in the key, no
    // data; kept only as a record of the story (nothing replays it).
    if(kind=="step"){
#ifndef MUTANT_STEP_DATA
        if(key<1||key>=(int64_t(1)<<52)||value!=1||(key>>32)<1)return refuse(400,"step","a key (mission << 32 | message hash) and the value 1 are needed");
#endif
        party=supplyParty(me->id);
#ifndef MUTANT_STEP_FLOOD
        auto& says=stepSays_[me->id];while(!says.empty()&&now-says.front()>=StepWindowSeconds)says.pop_front();
        if(says.size()>=StepBurst)return refuse(429,"step-flood","you say story steps too fast");
        says.push_back(now);
#endif
    }
    // A cutscene the player is in (cutscenevote.h): his own entry per cutscene (key) and player (the party is his number),
    // the state in value, generation, flags, sequence and seconds in data. The rule `cutscene_skip` decides; `each` has no vote.
    if(kind=="cutscene"){
#ifndef MUTANT_CUTSCENE_RULE
        if(policy_.cutsceneSkip=="each")return refuse(403,"cutscene-off","cutscenes are skipped by each player on this server");
#endif
        const Value& v=d.get("data");
        if(v.kind()!=json::Value::Array||v.items().size()!=4)return refuse(400,"cutscene","a key, a state 0..5 and four whole numbers (generation, flags, sequence, seconds in) are needed");
#ifndef MUTANT_CUTSCENE_DATA
        auto whole=[](const Value& x,int64_t least,int64_t most){return x.isInt()&&x.integer()>=least&&x.integer()<=most;};
        if(key<1||key>cutscene::KeyMax||value>cutscene::StateMax||!whole(v.items()[0],1,cutscene::GenerationMax)||
           !whole(v.items()[1],0,cutscene::FlagMax)||(v.items()[1].integer()&3)==3||!whole(v.items()[2],1,cutscene::SequenceMax)||!whole(v.items()[3],0,cutscene::InSecondsMax))
            return refuse(400,"cutscene","a key, a state 0..5 and four whole numbers (generation, flags, sequence, seconds in) are needed");
#endif
        for(auto& x:v.items())data.push_back(x.real(0));
        party=supplyParty(me->id);
#ifndef MUTANT_CUTSCENE_SERVER_FLOOD
        auto& says=cutsceneSays_[me->id];while(!says.empty()&&now-says.front()>=cutscene::SayWindowSeconds)says.pop_front();
        if(says.size()>=cutscene::SayBurst)return refuse(429,"cutscene-flood","you say cutscene states too fast");
        says.push_back(now);
#endif
    }
    // A story fact as one game reads it (storyfacts.h, docs/reference/features/story-facts.md): the key is the fact's wire id, the
    // value its value; the server keeps one entry per fact (party 0), merged by the rules of its class. The rule `cargo` decides.
    if(kind=="fact"){
#ifndef MUTANT_FACTS_RULE
        if(policy_.cargo!="on")return refuse(403,"facts-off","story facts are not shared on this server (the rule cargo is off)");
#endif
#ifndef MUTANT_FACTS_FLOOD
        auto& says=factSays_[me->id];while(!says.empty()&&now-says.front()>=storyfacts::SayWindowSeconds)says.pop_front();
        if(says.size()>=storyfacts::SayBurst)return refuse(429,"fact-flood","you say story facts too fast");
        says.push_back(now);
#endif
    }
    // A story order handed in, for everyone who has it (orderdone.h, docs/design/one-hand-in.md). The rule `cargo` decides.
    if(kind=="orderdone"){
#ifndef MUTANT_ORDERDONE_RULE
        if(policy_.cargo!="on")return refuse(403,"orders-off","orders are each player's own on this server");
#endif
        const Value& v=d.get("data");
        if(v.kind()!=Value::Null&&!v.isArray())return refuse(400,"orderdone","data is a facility and its state");
        for(auto& x:v.items())data.push_back(x.real(std::nan("")));
#ifndef MUTANT_ORDERDONE_PAYLOAD
        if(!orderdone::valid(key,value,data))return refuse(400,"orderdone","a mission, 1 handed in or 0 taken back, and the facility with its state are needed");
#endif
        size_t held=0;for(auto& e:events_)held+=std::get<0>(e.first)=="orderdone";
        if(held>=orderdone::Most&&!events_.count(std::make_tuple(kind,key,int64_t(0))))return refuse(429,"event-limit","too many finished orders");
    }
#ifndef MUTANT_EVENTS_OFF
    // A structure's level, what was put into it and its wear follow the structure (shared as the policy shares it);
    // orders the cargo rule; the others are the enemies' rule.
    if(kind!="level"&&kind!="supply"&&kind!="wear"&&kind!="cutscene"&&kind!="timer"&&kind!="cutplan"&&kind!="step"&&kind!="fact"&&kind!="orderdone"&&kind!="orderclaim"&&kind!="orderhide"&&kind!="setting"&&kind!="subtitle"&&kind!="titleflow"&&!orderKind(kind)&&policy_.enemies!="on")return refuse(403,"enemies-off","enemies are each player's own on this server");
#endif
    if(kind=="cleared"){
        for(auto& x:d.get("place").items())place.push_back(x.real(std::nan("")));
        for(auto& x:d.get("data").items())data.push_back(x.real(std::nan("")));
#ifndef MUTANT_CLEARED_PAYLOAD
        if(!clearedareas::valid(key,value,place,data))return refuse(400,"cleared","a bounded cleared place, radius, seconds left and area are needed");
#endif
    }
    if(kind=="voidout"){
        for(auto& x:d.get("place").items())place.push_back(x.real(std::nan("")));
        for(auto& x:d.get("data").items())data.push_back(x.real(std::nan("")));
#ifndef MUTANT_VOIDOUT_PAYLOAD
        if(!voidouts::valid(key,value,place,data))return refuse(400,"voidout","a bounded crater place, radius, yaw and area are needed");
#endif
    }
    for(auto it=events_.begin();it!=events_.end();){if(now-it->second.at>eventKeep(std::get<0>(it->first)))it=events_.erase(it);else ++it;}
#ifdef MUTANT_EVENTS_PARTY
    party=0;   // the mutant: one entry per order, whoever's run it was
#endif
    const auto at=std::make_tuple(kind,key,party);
#ifndef MUTANT_EVENTS_UNLIMITED
    if(events_.size()>=EventsMax&&!events_.count(at))return refuse(429,"event-limit","too many world events now");
#endif
    auto found=events_.find(at);
    if(kind=="caseready"){
#ifndef MUTANT_STORY_FINISH_SEQUENCE
        if(found!=events_.end()&&found->second.serials[me->id]>=uint64_t(d.get("serial").integer()))return refuse(409,"ready-sequence","an older finish announcement was ignored");
#endif
        events_[at].serials[me->id]=uint64_t(d.get("serial").integer());
    }
    if(storycases::finishKind(kind)){
        auto& last=events_[at].serials[me->id];const uint64_t serial=uint64_t(d.get("serial").integer());
#ifndef MUTANT_EARLY_SERVER_SEQUENCE
        if(last>=serial)return refuse(409,"finish-sequence","an older early-finish announcement was ignored");
#endif
        last=serial;
    }
    if(kind=="supply"){
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)=="supply"&&e.second.by==me->id)++mine;
#ifndef MUTANT_EVENTS_SUPPLY_UNLIMITED
        if(found==events_.end()&&mine>=SupplyPerPlayer)return refuse(429,"supply-limit","you have put things into too many structures here");
#endif
        // The same counts again (a game says its totals after every start): kept, and nobody reads them again.
        if(found!=events_.end()&&found->second.data==data){found->second.at=now;Value out=Value::object();out.set("format",1);return ok(out);}
        dirty_=true;
    }
    if(kind=="cutscene"){
        // One entry per cutscene and player; his finished ones make room for new ones. A state is only replaced by a later one:
        // a higher generation, or the same generation and a higher sequence; the same again is his repeat and only keeps it.
        if(found!=events_.end()&&found->second.by==me->id){
#ifndef MUTANT_CUTSCENE_ORDER
            const auto& old=found->second.data;
            const bool newer=data[0]>old[0]||(data[0]==old[0]&&data[2]>old[2]),same=data[0]==old[0]&&data[2]==old[2]&&value==found->second.value&&data[1]==old[1];
            if(!newer&&!same)return refuse(409,"cutscene-old","an older cutscene state was ignored");
#endif
        }else if(found!=events_.end())return refuse(409,"cutscene-party","this entry belongs to another player");
#ifndef MUTANT_CUTSCENE_UNLIMITED
        if(found==events_.end()){
            size_t mine=0;auto oldest=events_.end();
            for(auto it=events_.begin();it!=events_.end();++it)if(std::get<0>(it->first)=="cutscene"&&it->second.by==me->id){
                ++mine;if(cutscene::left(int(it->second.value))&&(oldest==events_.end()||it->second.at<oldest->second.at))oldest=it;}
            if(mine>=cutscene::PerPlayer){if(oldest==events_.end())return refuse(429,"cutscene-limit","you are in too many cutscenes here");events_.erase(oldest);}
        }
#endif
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;
        Value out=Value::object();out.set("format",1);return ok(out);
    }
    if(kind=="titleflow"){
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)=="titleflow"&&e.second.by==me->id)++mine;
#ifndef MUTANT_TITLEFLOW_UNLIMITED
        if(found==events_.end()&&mine>=orderflags::TitlePerPlayer)return refuse(429,"titleflow-limit","you are in too many title flow sessions at once");
#endif
        if(found!=events_.end()&&found->second.by==me->id&&found->second.data.size()==4){
#ifndef MUTANT_TITLEFLOW_STALE
            if(value!=orderflags::TitleIdle&&int64_t(data[0])<int64_t(found->second.data[0]))return refuse(409,"titleflow-stale","an older title flow nonce was ignored");
#endif
            // Idempotent heartbeat / repeat of identical state: refresh expiry without bumping stamp.
            if(found->second.value==value&&found->second.data==data){found->second.at=now;Value out=Value::object();out.set("format",1);out.set("leader",isHostLocked(me->key));return ok(out);}
        }else if(found!=events_.end()&&found->second.by!=me->id){return refuse(409,"titleflow-party","this title flow entry belongs to another player");}
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;
        Value out=Value::object();out.set("format",1);out.set("leader",isHostLocked(me->key));return ok(out);
    }
    if(kind=="orderclaim"||kind=="orderhide"||kind=="setting"||kind=="subtitle"){
        const size_t most=kind=="orderclaim"?orderflags::ClaimPerPlayer:kind=="orderhide"?orderflags::HidePerPlayer:kind=="setting"?orderflags::SettingPerPlayer:orderflags::SubtitlePerPlayer;
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)==kind&&e.second.by==me->id)++mine;
#ifndef MUTANT_ORDERFLAGS_UNLIMITED
        if(found==events_.end()&&mine>=most)return refuse(429,(kind+"-limit").c_str(),"you say too many of these at once");
#endif
        uint64_t since=0;const uint64_t stamp=++stamps_;
        if(kind=="orderclaim")since=found==events_.end()?stamp:orderflags::sinceOf(found->second.value==1,found->second.at,uint64_t(found->second.number),now,stamp);
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=stamp;e.data=data;e.name=text;e.category=speaker;e.number=int64_t(since);
        Value out=Value::object();out.set("format",1);
        if(kind=="orderclaim"){   // the server decides: the answer names the holder of the order's completion now
            std::vector<orderflags::Claim> claims;std::vector<int64_t> parties;
            for(auto& x:events_)if(std::get<0>(x.first)=="orderclaim"&&std::get<1>(x.first)==key){
                claims.push_back({std::get<2>(x.first),uint64_t(x.second.number),x.second.at,x.second.value==1});parties.push_back(std::get<2>(x.first));}
            const int h=orderflags::holder(claims,now);
            out.set("holder",h<0?int64_t(0):parties[size_t(h)]);out.set("granted",h>=0&&parties[size_t(h)]==party);
        }
        return ok(out);
    }
    if(kind=="cutplan"||kind=="step"){
        const size_t most=kind=="step"?StepPerPlayer:CutPlanPerPlayer;
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)==kind&&e.second.by==me->id)++mine;
#ifndef MUTANT_CUTPLAN_UNLIMITED
        if(found==events_.end()&&mine>=most)return refuse(429,kind=="step"?"step-limit":"cutplan-limit","you say too many of these at once");
#endif
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;
        Value out=Value::object();out.set("format",1);return ok(out);
    }
    if(kind=="fact"){
        const storyfacts::Row* row=storyfacts::find(key);
        storyfacts::Held held;
        if(found!=events_.end()){held.have=true;held.value=found->second.value;held.leader=!found->second.data.empty()&&found->second.data[0]==1;held.at=found->second.at;}
        const bool leader=isHostLocked(me->key);
        const auto verdict=storyfacts::merge(row,held,value,leader,now);
        if(verdict.bad)return refuse(400,"fact",verdict.why);
        Value out=Value::object();out.set("format",1);
        if(!verdict.take){out.set("kept",found==events_.end()?int64_t(0):found->second.value);out.set("why",verdict.why);return ok(out);}
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data={leader?1.0:0.0};
        dirty_=true;++changes_;
        out.set("kept",value);out.set("why",verdict.why);return ok(out);
    }
    if(kind=="orderdone"){
        orderdone::Held held;if(found!=events_.end()&&found->second.value==1){held.have=true;held.own=found->second.by==me->id;held.data=found->second.data;}
        const auto act=orderdone::merge(held,value,data);
        if(act!=orderdone::Act::Keep){
            auto& e=events_[at];if(!held.have||act==orderdone::Act::Drop)e.by=me->id;
            e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;dirty_=true;++changes_;}   // taken back: kept as a 0, so that everyone reads it
        Value out=Value::object();out.set("format",1);return ok(out);
    }
    if(kind=="timer"){
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)=="timer"&&e.second.by==me->id)++mine;
#ifndef MUTANT_TIMER_UNLIMITED
        if(found==events_.end()&&mine>=TimerPerPlayer)return refuse(429,"timer-limit","you say too many timers at once");
#endif
        // Not kept with the world and counted in no stat: every say is fresh.
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;
        Value out=Value::object();out.set("format",1);return ok(out);
    }
    if(kind=="wear"){
        size_t mine=0;for(auto& e:events_)if(std::get<0>(e.first)=="wear"&&e.second.by==me->id)++mine;
#ifndef MUTANT_EVENTS_WEAR_UNLIMITED
        if(found==events_.end()&&mine>=WearPerPlayer)return refuse(429,"wear-limit","you say too many structures at once");
#endif
        // Not kept with the world (the durability lives in each save) and counted in no stat: every say is fresh.
        auto& e=events_[at];e.by=me->id;e.value=value;e.at=now;e.stamp=++stamps_;e.data=data;
        Value out=Value::object();out.set("format",1);return ok(out);
    }
#ifndef MUTANT_LINK_EVENTS_LEADER
    if(kind=="order"&&(value==1||value==3)&&
       (found==events_.end()||found->second.leader.empty())&&linkedParty(at,now))
        return refuse(403,"order-party","this party belongs to a player on a linked server");
#endif
#ifndef MUTANT_EVENTS_LEADER
    // Only who started a party says its start again or gives it up for everyone in it; the others say a success or a unit.
    if(kind=="order"&&found!=events_.end()&&!found->second.leader.empty()&&found->second.leader!=me->id&&(value==1||value==3))
        return refuse(403,"order-party","only the player who took this order for their party starts or gives it up");
#endif
    players_.at(me->key).stats.event(kind,key,party,value);dirty_=true;
    // A gazer several players hurt: what each took of it adds up, however they said it, and everyone hears what is left. A say that
    // takes back what he took before is a game begun anew. Its death (`gazer`) ends the sum.
    int64_t left=value;bool everyone=false;auto& e=events_[at];
    if(const int64_t dealt=d.get("dealt").isInt()?d.get("dealt").integer():-1;kind=="bosslife"&&key>=GazerLifeBit&&dealt>=0){
        if(dealt>0){auto& his=e.dealt[me->id];if(dealt<his.second)his.first=std::min<int64_t>(1000,his.first+his.second);his.second=std::min<int64_t>(1000,dealt);}
        int64_t all=0;for(auto& x:e.dealt)all+=x.second.first+x.second.second;
#ifndef MUTANT_GAZER_LIFE_LOWEST
        left=std::max<int64_t>(1,std::min(value,1000-all));
#endif
        everyone=left<value;}
    if(kind=="gazer")events_.erase(std::make_tuple(std::string("bosslife"),key|GazerLifeBit,int64_t(0)));
    e.by=me->id;e.value=left;e.everyone=everyone;e.at=now;e.stamp=++stamps_;
    if(kind=="caseready"){
        if(orderNumber)e.number=orderNumber;
        if(!orderCategory.empty())e.category=orderCategory;
        if(!orderName.empty())e.name=orderName;}
    if(kind=="order"&&value==1&&e.leader.empty())e.leader=me->id;
    if(orderKind(kind)||kind=="voidout"||kind=="cleared"){e.place=place;e.data=data;}
    if(kind=="voidout"){dirty_=true;++changes_;}
    if(kind=="supply")e.data=data;
    Value out=Value::object();out.set("format",1);return ok(out);
}
// ---- Deliveries made together (together.h; README "Deliveries made together").
uint64_t World::togetherRelay(const std::string& token,const Player& p,const std::string& me){
    if(policy_.identity=="keys"){   // the token's account is a key: its relay id is made from it, whatever the game says
        auto t=noticeTokens_.find(token);return t==noticeTokens_.end()?0:relayIdOf(t->second.account);}
    // Identity none: the game says its relay id (nothing is protected against a player acting as another there).
    if(me.empty()||me.size()>15||me.find_first_not_of("0123456789")!=std::string::npos)return 0;
    const uint64_t id=std::stoull(me);if(!id)return 0;
    if(!p.id.empty()){
        if(!togetherPlayers_.count(id)&&togetherPlayers_.size()>=together::TrailPlayers)togetherPlayers_.erase(togetherPlayers_.begin());
        togetherPlayers_[id]=p.id;}
    return id;
}
void World::togetherLikes(int64_t now){
    for(auto* c:togetherBook_.unliked()){
        if(c->helperPlayer.empty()){
            if(policy_.identity=="keys"){for(auto& p:players_)if(relayIdOf(p.first)==c->helper){c->helperPlayer=p.second.id;break;}}
            else{auto f=togetherPlayers_.find(c->helper);if(f!=togetherPlayers_.end())c->helperPlayer=f->second;}}
        if(c->helperPlayer.empty()||!playerById(c->helperPlayer))continue;
        c->liked=true;dirty_=true;++changes_;
        if(c->helperPlayer==c->porterPlayer)continue;   // one account under two relay ids: no likes for himself
        Like l;l.to=c->helperPlayer;l.from=c->porterPlayer;l.object=c->id;l.type="together";l.time=now;l.points=c->likes;
        if(likes_.size()>=MaxLikes)likes_.erase(likes_.begin());
        likes_.push_back(l);
        note("together: "+c->helperPlayer+" credited "+std::to_string(c->likes)+" likes for delivering with "+c->porterName);}
}
Reply World::togetherSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_TOGETHER_TOKEN
    if(!me)return noticeTokenRefused();
#else
    static const Player nobody;if(!me)me=&nobody;   // the mutant: any token
#endif
#ifndef MUTANT_TOGETHER_RULE
    if(policy_.together!="on")return refuse(403,"together-off","deliveries made together are not credited on this server");
#endif
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"together","not JSON");}
    auto finite=[&](const char* k,double& out){const Value& v=d.get(k);if(!v.isInt()&&v.kind()!=json::Value::Real)return false;out=v.real();return std::isfinite(out)&&std::fabs(out)<1e7;};
    together::Delivery dl;
    const Value& order=d.get("order");const Value& helpers=d.get("helpers");
    if(!order.isInt()||order.integer()<1||!finite("x",dl.place.x)||!finite("y",dl.place.y)||!finite("z",dl.place.z)||!helpers.isArray()||helpers.items().size()>together::HelpersMax)
        return refuse(400,"together","an order (an integer above 0), a place (x, y, z) and at most 16 helpers are needed");
    for(auto& h:helpers.items()){if(!h.isInt()||h.integer()<1||h.integer()>999999999999999)return refuse(400,"together","a helper is a relay id");dl.helpers.push_back(uint64_t(h.integer()));}
    dl.order=order.integer();dl.number=std::clamp<int64_t>(d.get("number").integer(),0,together::NumberMax);dl.cases=std::clamp<int64_t>(d.get("cases").integer(),0,together::CasesMax);
    dl.premium=d.get("premium").boolean();dl.place.at=now;
    std::string meText;{const Value& m=d.get("me");if(m.isInt()&&m.integer()>0)meText=std::to_string(m.integer());}
    dl.porter=togetherRelay(token,*me,meText);dl.porterPlayer=me->id;dl.porterName=me->name;
    if(!dl.porter)return refuse(409,"together-who","the server does not know your game's relay id");
    {auto f=spots_.find(dl.porter);if(f!=spots_.end()&&!f->second.name.empty())dl.porterName=f->second.name;}
    if(dl.porterName.size()>together::NameBytes)dl.porterName.resize(together::NameBytes);
    if(!together::porterThere(trails_,dl.porter,dl.place,now))return refuse(409,"together-away","the relay did not have your game near that place in the last minute");
    if(!togetherBook_.allow(dl.porter,now))return refuse(429,"together-limit","too many deliveries said in the last hour");
    auto nameOf=[this](uint64_t id){auto f=spots_.find(id);return f==spots_.end()?std::string():f->second.name;};
    auto playerOf=[this](uint64_t id){
        if(policy_.identity=="keys"){for(auto& p:players_)if(relayIdOf(p.first)==id)return p.second.id;return std::string();}
        auto f=togetherPlayers_.find(id);return f==togetherPlayers_.end()?std::string():f->second;};
    auto outcome=togetherBook_.say(trails_,dl,now,playerOf,nameOf,[this]{return ++stamps_;},epoch_+"x");
    Value credited=Value::array(),refused=Value::array();
    for(auto* c:outcome.credited){Value v=Value::object();v.set("id",int64_t(c->helper));v.set("name",nameOf(c->helper));v.set("likes",c->likes);credited.push(v);}
    for(auto& r:outcome.refused){Value v=Value::object();v.set("id",int64_t(r.first));v.set("why",r.second);refused.push(v);}
    if(!outcome.credited.empty()){dirty_=true;++changes_;note("together: "+dl.porterName+" delivered order "+std::to_string(dl.order)+" with "+std::to_string(outcome.credited.size())+" near");}
    togetherLikes(now);
    Value out=Value::object();out.set("format",1);out.set("credited",credited);out.set("refused",refused);return ok(out);
}
Reply World::togetherRead(const std::string& token,const std::string& since,const std::string& me,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* p=chatPlayer(token,now);
    if(!p)return noticeTokenRefused();
    const uint64_t self=togetherRelay(token,*p,me);
    togetherBook_.prune(now);togetherLikes(now);
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_){after=n;full=false;}}
    const bool on=policy_.together=="on";Value list=Value::array();
    if(self&&on)for(auto* c:togetherBook_.read(self,after)){
        Value v=Value::object();v.set("id",c->id);v.set("from",c->porterName);v.set("order",c->order);v.set("number",c->number);v.set("cases",c->cases);
        v.set("premium",c->premium);v.set("likes",c->likes);v.set("age",std::max<int64_t>(0,now-c->at));
        Value w=Value::array();for(auto& n:c->with)w.push(n);v.set("with",w);list.push(v);}
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("known",self!=0);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("wait_ms",timers().togetherWaitMs);out.set("credits",list);return ok(out);
}
Reply World::eventRead(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_EVENTS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_){after=n;full=false;}}
    const bool on=policy_.enemies=="on";
#ifndef MUTANT_EVENTS_ORDERS_RULE
    const bool orders=policy_.cargo=="on";
#else
    const bool orders=true;
#endif
    // A whole number goes out as an integer (a unit's packed word is exact), anything else as a real.
    auto exact=[](double x){return std::floor(x)==x&&std::fabs(x)<9e15?Value(int64_t(x)):Value(x);};
    // Read in change order so a capped response can resume at its last event.
    // Persistent crater history can outgrow a page without losing the tail.
    std::vector<decltype(events_)::const_iterator> ordered;
    for(auto it=events_.cbegin();it!=events_.cend();++it)ordered.push_back(it);
    std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){return a->second.stamp<b->second.stamp;});
    // Timefall wear (README "Timefall wear kept in step"): per structure one game's durability is the one the others
    // follow. Among the entries said in the last WearFreshSeconds: its builder's (the lowest party of those who say
    // they built it), else the lowest party's. Only that entry is handed, and not to its own game.
    std::map<int64_t,decltype(events_)::const_iterator> wearLead;
    for(auto it=events_.cbegin();it!=events_.cend();++it){
        if(std::get<0>(it->first)!="wear"||it->second.data.size()!=2)continue;
#ifndef MUTANT_EVENTS_WEAR_STALE
        if(now-it->second.at>WearFreshSeconds)continue;
#endif
        const Player* by=playerById(it->second.by);if(!by||!contributes(*by))continue;
        auto& lead=wearLead.try_emplace(std::get<1>(it->first),it).first->second;if(lead==it)continue;
#ifndef MUTANT_EVENTS_WEAR_BUILDER
        const bool built=it->second.data[1]==1,leadBuilt=lead->second.data[1]==1;
        if(built!=leadBuilt){if(built)lead=it;continue;}
#endif
        if(std::get<2>(it->first)<std::get<2>(lead->first))lead=it;}
    Value list=Value::array();uint64_t cursor=stamps_;bool more=false;
    for(auto it:ordered){const auto& e=*it;
        const std::string& kind=std::get<0>(e.first);
        if(orderKind(kind)?!orders:(!on&&kind!="level"&&kind!="supply"&&kind!="wear"&&kind!="cutscene"&&kind!="timer"&&kind!="cutplan"&&kind!="step"&&kind!="fact"&&kind!="orderdone"&&kind!="orderclaim"&&kind!="orderhide"&&kind!="setting"&&kind!="subtitle"&&kind!="titleflow"))continue;
#ifndef MUTANT_CUTPLAN_READ_RULE
        if(kind=="cutplan"&&policy_.cutsceneSkip=="each")continue;
#endif
#ifndef MUTANT_CUTWATCH_READ_RULE
        if(kind=="cutplan"&&policy_.cutsceneWatch=="off")continue;
#endif
#ifndef MUTANT_TIMER_READ_RULE
        if(kind=="timer"&&!orders)continue;
#endif
#ifndef MUTANT_FACTS_READ_RULE
        if(kind=="fact"&&!orders)continue;
#endif
#ifndef MUTANT_ORDERDONE_READ_RULE
        if(kind=="orderdone"&&!orders)continue;
#endif
#ifndef MUTANT_ORDERFLAGS_READ_RULE
        if((kind=="orderclaim"||kind=="orderhide")&&!orders)continue;
#endif
#ifndef MUTANT_TITLEFLOW_READ_RULE
        if(kind=="titleflow"&&(policy_.storySave!="on"||!orders))continue;
#endif
#ifndef MUTANT_CUTSCENE_READ_RULE
        if(kind=="cutscene"&&policy_.cutsceneSkip=="each")continue;
#endif
#ifndef MUTANT_EVENTS_WEAR_AUTHORITY
        if(kind=="wear"){auto lead=wearLead.find(std::get<1>(e.first));if(lead==wearLead.end()||lead->second!=it)continue;}
#else
        if(kind=="wear"&&wearLead.find(std::get<1>(e.first))==wearLead.end())continue;
#endif
#ifndef MUTANT_EVENTS_SUPPLY_RULE
        if(kind=="supply"){const Player* by=playerById(e.second.by);if(!by||!contributes(*by))continue;}   // whatever stops him now stops what he put in before
#endif
#ifndef MUTANT_EVENTS_OWN
        if(e.second.by==myId&&!e.second.everyone&&kind!="caseready"&&!storycases::finishKind(kind)
#ifndef MUTANT_FACTS_OWN
           &&kind!="fact"
#endif
#ifndef MUTANT_ORDERDONE_OWN
           &&kind!="orderdone"    // who said it hears it too: a later session of theirs takes it back when the order is open again
#endif
#ifndef MUTANT_ORDERFLAGS_OWN
           &&kind!="orderclaim"   // a claimant hears his own claim too: the holder is worked out from every claim
#endif
#ifndef MUTANT_TITLEFLOW_OWN
           &&kind!="titleflow"    // a participant hears his own title state too (confirms party and server-verified leader)
#endif
#ifdef MUTANT_TIMER_OWN
           &&kind!="timer"
#endif
           )continue;
#endif
#ifndef MUTANT_EVENTS_FOREVER
        if(now-e.second.at>eventKeep(kind))continue;
#endif
        if(!full&&e.second.stamp<=after)continue;
        if(list.items().size()>=BuiltFullMax){more=true;break;}
        cursor=e.second.stamp;
        Value v=Value::object();v.set("kind",kind);v.set("key",std::get<1>(e.first));v.set("value",e.second.value);
        if(kind=="caseready"||storycases::finishKind(kind)){
            v.set("stamp",int64_t(e.second.stamp));v.set("own",e.second.by==myId);}
        if(kind=="caseready"){
            if(e.second.number)v.set("number",e.second.number);
            if(!e.second.category.empty())v.set("category",e.second.category);
            if(!e.second.name.empty())v.set("name",e.second.name);
            if(auto* player=playerById(e.second.by))v.set("by_name",player->name);   // whose readiness: the server's name for him (the name above is the order's)
        }
        if(orderKind(kind)||kind=="voidout"||kind=="cleared"){
            if(kind=="finishask")if(auto* player=playerById(e.second.by))v.set("name",player->name);   // the server says whose question it is
            if(kind=="voidout"||kind=="cleared"){if(auto* player=playerById(e.second.by))v.set("name",player->name);}
            else v.set("party",std::get<2>(e.first));
            v.set("age",std::max<int64_t>(0,now-e.second.at));
            if(!e.second.place.empty()){Value p=Value::array();for(double x:e.second.place)p.push(exact(x));v.set("place",p);}
            if(!e.second.data.empty()){Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}}
        if(kind=="cutscene"){
            v.set("party",std::get<2>(e.first));v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));
#ifndef MUTANT_CUTSCENE_NAME
            if(auto* player=playerById(e.second.by))v.set("name",player->name);   // whose vote: the story display names the voters
#endif
            Value p=Value::array();for(size_t i=0;i<e.second.data.size();++i){
                int64_t x=int64_t(e.second.data[i]);
#ifndef MUTANT_CUTSCENE_HOST
                if(i==1){const Player* by=playerById(e.second.by);if(by&&isHostLocked(by->key))x|=cutscene::FlagHost;}   // the server says who is the host
#endif
                p.push(x);}
            v.set("data",p);}
        if(kind=="cutplan"||kind=="step"){
            v.set("party",std::get<2>(e.first));v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));
            if(auto* player=playerById(e.second.by))v.set("name",player->name);
            if(kind=="cutplan"){Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}}
        if(kind=="titleflow"){
            v.set("party",std::get<2>(e.first));v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));v.set("own",e.second.by==myId);
            const Player* by=playerById(e.second.by);
            if(by)v.set("name",by->name);
#ifndef MUTANT_TITLEFLOW_READ_LEADER
            v.set("leader",by&&isHostLocked(by->key));
#else
            v.set("leader",true);
#endif
            Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}
        if(kind=="orderclaim"||kind=="orderhide"||kind=="setting"||kind=="subtitle"){
            v.set("party",std::get<2>(e.first));v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));v.set("own",e.second.by==myId);
            if(auto* player=playerById(e.second.by))v.set("name",player->name);
            if(kind=="orderclaim")v.set("since",e.second.number);
            if(kind=="subtitle"&&e.second.value==1){v.set("text",e.second.name);v.set("speaker",e.second.category);Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}}
        if(kind=="fact"){   // the group's value: its age, the sender's name and whether he is the leader (never an account)
            v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));
            if(auto* player=playerById(e.second.by))v.set("name",player->name);
            v.set("own",e.second.by==myId);v.set("leader",!e.second.data.empty()&&e.second.data[0]==1);}
        if(kind=="orderdone"){
            v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("own",e.second.by==myId);
            if(auto* player=playerById(e.second.by))v.set("name",player->name);
            Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}
        if(kind=="timer"){
            v.set("party",std::get<2>(e.first));v.set("age",std::max<int64_t>(0,now-e.second.at));v.set("stamp",int64_t(e.second.stamp));
            if(auto* player=playerById(e.second.by))v.set("name",player->name);
            Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}
        if(kind=="supply"||kind=="wear"){v.set("party",std::get<2>(e.first));Value p=Value::array();for(double x:e.second.data)p.push(exact(x));v.set("data",p);}
        list.push(v);}
    appendLinkedEvents(list,myId,after,full,now);
#ifdef MUTANT_VOIDOUT_PAGE
    more=false;
#endif
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("orders",orders);out.set("version",epoch_+"-"+std::to_string(more?cursor:stamps_));out.set("full",full);out.set("wait_ms",timers().eventWaitMs);out.set("events",list);out.set("you",supplyParty(myId));   // the reader's own party: his own cutscene events are never sent back to him
    return ok(out);
}
Reply World::mapRead(const std::string& token,int64_t now,const std::string& xText,const std::string& yText,const std::string& areaText){
    std::lock_guard<std::mutex> g(lock_);
#ifndef MUTANT_MAP_TOKEN
    if(!chatPlayer(token,now))return noticeTokenRefused();
#endif
    auto number=[](const std::string& s,double& out){if(s.empty()||s.size()>24)return false;char* end=nullptr;out=std::strtod(s.c_str(),&end);return end&&!*end&&std::isfinite(out);};
    double x=0,y=0,wanted=0;const bool placed=number(xText,x)&&number(yText,y);const uint32_t area=number(areaText,wanted)&&wanted>=1&&wanted<=65535?uint32_t(wanted):0;
    Value out=Value::object(),list=Value::array();out.set("format",1);out.set("on",policy_.map=="on");size_t seen=0;
#ifndef MUTANT_MAP_OFF
    if(policy_.map=="on"){
#else
    {
#endif
        uint64_t me=0;Viewer choice;
        if(policy_.identity=="keys"){auto t=noticeTokens_.find(token);if(t!=noticeTokens_.end())me=relayIdOf(t->second.account);if(me)choice=viewerOf(me);}
        std::vector<std::pair<double,std::map<uint64_t,Spot>::const_iterator>> found;
#ifndef MUTANT_MAP_CHOICE
        if(choice.show!="nobody")
#endif
        for(auto e=spots_.cbegin();e!=spots_.cend();++e){
            auto& s=e->second;
#ifndef MUTANT_MAP_STALE
            if(s.at+MapFreshSeconds<now)continue;
#endif
            ++seen;
#ifndef MUTANT_MAP_SELF
            if(e->first==me)continue;
#endif
#ifndef MUTANT_MAP_CHOICE
            if(choice.show=="friends"&&!choice.friends.count(e->first))continue;
#endif
#ifndef MUTANT_MAP_AREA
            if(area&&s.area&&s.area!=area)continue;
#endif
            found.emplace_back(placed?(s.x-x)*(s.x-x)+(s.y-y)*(s.y-y):0.0,e);}
#ifndef MUTANT_MAP_NEAREST
        if(placed)std::stable_sort(found.begin(),found.end(),[](auto& a,auto& b){return a.first<b.first;});
#endif
        for(size_t i=0;i<found.size()&&i<MapPlayersMax;++i){auto& e=*found[i].second;auto& s=e.second;
            Value v=Value::object();v.set("id",std::to_string(e.first));v.set("name",s.name);v.set("x",s.x);v.set("y",s.y);v.set("z",s.z);if(s.haveYaw)v.set("yaw",s.yaw);if(s.area)v.set("area",int64_t(s.area));
            list.push(v);}
    }
    out.set("players",list);out.set("wait_ms",std::min<int64_t>(timers().mapWaitMaxMs,std::max<int64_t>(timers().mapWaitMinMs,int64_t(seen)*20)));Reply r;r.body=out.dump();return r;
}
// Map markers shared (pins.h): the whole set a game says replaces its player's last; the others read every set still
// fresh, under the policy's `map` as the players' places on the map are.
Reply World::pinsSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_PINS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
#ifndef MUTANT_PINS_OFF
    if(policy_.map!="on")return refuse(403,"map-off","the map is each player's own on this server");
#endif
    std::vector<pins::Pin> set;std::string why;
    if(!pins::parse(body,set,why))return refuse(400,"pins",why);
    const size_t count=set.size();
    if(!pins_.say(me?me->id:std::string(),me?me->name:std::string(),std::move(set),now))return refuse(429,"pins-rate","the map's pins are said too often");
    Value out=Value::object();out.set("format",1);out.set("pins",int64_t(count));return ok(out);
}
Reply World::pinsRead(const std::string& token,int64_t now,const std::string& xText,const std::string& yText,const std::string& areaText){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_PINS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    auto number=[](const std::string& s,double& out){if(s.empty()||s.size()>24)return false;char* end=nullptr;out=std::strtod(s.c_str(),&end);return end&&!*end&&std::isfinite(out);};
    pins::Ask ask;double wanted=0;ask.me=me?me->id:std::string();ask.placed=number(xText,ask.x)&&number(yText,ask.y);
    ask.area=number(areaText,wanted)&&wanted>=1&&wanted<=65535?uint32_t(wanted):0;
    // Under identity keys a relay id is a key's, so his choice of whom he is shown holds here as on the map; a banned
    // player's pins are nobody's to be shown.
    Viewer choice;if(me&&policy_.identity=="keys")if(uint64_t mine=relayIdOf(me->key))choice=viewerOf(mine);
    std::map<std::string,const Player*> byId;if(pins_.sets())for(auto& p:players_)byId[p.second.id]=&p.second;
    ask.shown=[&](const std::string& owner){
        auto found=byId.find(owner);const Player* p=found==byId.end()?nullptr:found->second;if(!p||p->banned)return false;
        if(choice.show=="nobody")return false;
        if(choice.show=="friends")return choice.friends.count(relayIdOf(p->key))>0;
        return true;};
    const bool on=policy_.map=="on";
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("wait_ms",timers().pinsWaitMs);
#ifndef MUTANT_PINS_OFF
    out.set("players",on?pins_.read(ask,now):Value::array());
#else
    out.set("players",pins_.read(ask,now));
#endif
    return ok(out);
}
uint64_t World::relayIdOf(const std::string& account) const {
    auto it=relayIds_.find(account);if(it!=relayIds_.end())return it->second;
    identity::PublicKey k{};uint64_t id=identity::keyOf(account,k)?identity::relayId(k):0;relayIds_[account]=id;return id;
}
World::Viewer World::relayViewer(uint64_t relayId) const {
    std::lock_guard<std::mutex> g(lock_);
    return viewerOf(relayId);
}
World::Viewer World::viewerOf(uint64_t relayId) const {
    Viewer v;v.cap=policy_.nearCap;
    if(policy_.identity!="keys")return v;   // a relay id is whatever the game says: nobody's choice or friends
    const auto* account=accountOf(relayId);const auto p=account?players_.find(*account):players_.end();if(p==players_.end())return v;
    v.show=p->second.showOthers;
    for(auto& f:p->second.friends)if(uint64_t id=relayIdOf(f))v.friends.insert(id);
    return v;
}
Spot relaySpot(const std::array<double,3>& p,bool haveYaw,double yaw,int64_t now){
    Spot s;
#ifndef MUTANT_COLLECTION_SPOT_AXES
    s.x=p[0];s.y=p[2];s.z=p[1];
#else
    s.x=p[0];s.y=p[1];s.z=p[2];
#endif
    s.haveYaw=haveYaw;s.yaw=yaw;s.at=now;return s;}
std::vector<uint64_t> relayEvictions(World& w){
    std::vector<uint64_t> out;
    for(auto& account:w.takeEvictions()){identity::PublicKey k{};if(identity::keyOf(account,k))out.push_back(identity::relayId(k));}
    return out;}
RelayViewer relayViewer(const World& w,uint64_t relayId,bool capGiven){
    auto v=w.relayViewer(relayId);RelayViewer r;r.chosen=!v.show.empty();
    r.show=v.show=="nobody"?ds::broadcast::Show::Nobody:v.show=="friends"?ds::broadcast::Show::Friends:ds::broadcast::Show::Everyone;
    r.friends=std::move(v.friends);r.cap=capGiven?-1:long(v.cap);return r;}
namespace {
// One JSON object with exactly these fields, each text (or `flags` true, `lists` an array of text): checked before
// anything changes. Empty `why`: the body is good.
Value body(const std::string& text,const std::vector<std::string>& fields,std::string& why,const std::vector<std::string>& flags={},const std::vector<std::string>& lists={}){
    Value in;
    try{if(text.size()>MaxApiBody)bad("too long");in=json::parseBody(text);if(!in.isObject())bad("not an object");}
    catch(const std::exception&){why="the body is a JSON object";return {};}
    auto has=[](const std::vector<std::string>& v,const std::string& s){return std::find(v.begin(),v.end(),s)!=v.end();};
    for(auto& m:in.members()){
        if(!has(fields,m.first)&&!has(flags,m.first)&&!has(lists,m.first)){why="unknown field "+m.first;return {};}
        if(has(flags,m.first)?m.second.kind()!=Value::Bool||!m.second.boolean():has(lists,m.first)?!m.second.isArray():!m.second.isString()){why=m.first+" is in the wrong form";return {};}
        if(has(lists,m.first))for(auto& i:m.second.items())if(!i.isString()){why=m.first+" is a list of text";return {};}}
    return in;
}
// The owner's calls (api.h): only with the owner's key.
Reply ownerApi(World& w,const std::string& method,const std::string& call,const std::string& text,const std::string& signer,int64_t now){
    const bool read=method=="GET"&&(call=="players"||call=="review"||call=="reports"),change=method=="POST"&&(call=="review"||call=="reports"||call=="remove-player"||call=="member"||call=="policy"||call=="ban"||call=="kick"||call=="reset-world-cargo");
    if(!read&&!change)return answer(404,"not found");
    if(signer.empty())return answer(401,"the owner's calls are signed with the owner's key");
#ifndef MUTANT_API_OWNER
    if(w.owner().empty()||signer!=w.owner())return answer(403,"only the owner's key does this");
#endif
    if(read)return ok(call=="players"?w.apiPlayers():call=="reports"?w.apiReports(now):w.apiWaiting());
    std::string why;
    try{
        Value out=Value::object();
        if(call=="reset-world-cargo"){
            auto d=json::parseBody(text);if(!d.get("area").isInt()||d.get("area").integer()<0||d.get("area").integer()>65535)return answer(400,"area: 0..65535");
            out.set("reset",uint64_t(w.resetWorldCargo(d.get("area").integer())));return ok(out);}
        if(call=="review"){
            Value in=body(text,{"accept","reject","accept_player"},why);if(!why.empty())return answer(400,why);
            if(in.members().size()!=1)return answer(400,"name one: accept, reject or accept_player");
            const auto& m=in.members().front();
            if(m.first=="accept_player")out.set("accepted",int64_t(w.reviewPlayer(m.second.string())));
            else out.set(m.first=="accept"?"accepted":"rejected",int64_t(w.review(m.second.string(),m.first=="accept")));
            out.set("waiting",w.apiWaiting().get("waiting"));return ok(out);}
        if(call=="reports"){
            Value in=body(text,{"done"},why);if(!why.empty())return answer(400,why);
            out.set("done",w.reportDone(in.get("done").string()));return ok(out);}
        if(call=="remove-player"){
            Value in=body(text,{"player"},why);if(!why.empty())return answer(400,why);
            if(in.get("player").string().empty())return answer(400,"player: a player id");
            out.set("removed",int64_t(w.removePlayer(in.get("player").string())));return ok(out);}
        // Kick and ban (README, "Kick and ban"): {"player":ID} ends his sessions and passes; {"player":ID,"ban":"yes|no"}.
        if(call=="kick"){
            Value in=body(text,{"player"},why);if(!why.empty())return answer(400,why);
            if(in.get("player").string().empty())return answer(400,"player: a player id");
            out.set("ended",int64_t(w.kick(in.get("player").string())));return ok(out);}
        if(call=="ban"){
            Value in=body(text,{"player","ban"},why);if(!why.empty())return answer(400,why);
            const std::string ban=in.get("ban").string();
            if(in.get("player").string().empty()||(ban!="yes"&&ban!="no"))return answer(400,"player and ban (yes or no)");
            w.ban(in.get("player").string(),ban=="yes");out.set("players",w.apiPlayers().get("players"));return ok(out);}
        if(call=="member"){
            Value in=body(text,{"player","member"},why);if(!why.empty())return answer(400,why);
            const std::string member=in.get("member").string();
            if(in.get("player").string().empty()||(member!="yes"&&member!="no"))return answer(400,"player and member (yes or no)");
            w.setPlayer(in.get("player").string(),"member="+member);out.set("players",w.apiPlayers().get("players"));return ok(out);}
        Value in=body(text,{"preset"},why,{},{"set"});if(!why.empty())return answer(400,why);
        if(!in.has("preset")&&!in.has("set"))return answer(400,"name a preset, settings to set, or both");
        Policy p;
        try{p=in.has("preset")?presetPolicy(in.get("preset").string()):w.policy();for(auto& s:in.get("set").items())setPolicy(p,s.string());}
        catch(const std::exception& e){return answer(400,e.what());}
        w.setPolicy(p);return ok(w.apiPolicy());
    }catch(const std::exception& e){return answer(403,e.what());}
}
}
Reply launcherApi(World& w,const std::string& method,const std::string& call,const std::string& player,const std::string& text,const std::string& signer,int64_t now,const AccountSource& source){
    if(call.compare(0,6,"owner/")==0)return ownerApi(w,method,call.substr(6),text,signer,now);
    const bool friends=call=="friends";   // GET reads the list, POST changes it
    // notice-token is taken as a change is: for any player under identity none, signed by its player under keys.
    const bool read=call=="policy"||call=="me"||call=="mine"||call=="contracts"||(friends&&method=="GET"),change=call=="choices"||call=="offer"||call=="withdraw"||call=="notice-token"||call=="collection"||call=="import"||(friends&&method!="GET"),pass=call=="ticket"||call=="relay-token";
#ifndef MUTANT_API_METHOD
    if((read&&method!="GET")||((change||pass)&&method!="POST")||(!read&&!change&&!pass))return answer(404,"not found");   // a change is never a GET
#else
    if(!read&&!change&&!pass)return answer(404,"not found");
#endif
    if(call=="policy")return ok(w.apiPolicy(now));
    const bool keys=w.policy().identity=="keys";
    const bool collect=call=="collection"||call=="import";
    // Who may act for `key`: under identity keys, or for a ticket or relay token, only a call signed with that key; a
    // signed call only for its signer; an account of a key never by an unsigned call.
    auto actor=[&](const std::string& key)->int{
#ifndef MUTANT_API_UNSIGNED
        if((keys||pass)&&signer.empty())return 401;
#else
        if(pass&&signer.empty())return 401;
#endif
#ifndef MUTANT_API_SIGNER_PLAYER
        if(!signer.empty()&&key!=signer)return 403;
#endif
#ifndef MUTANT_IDENTITY_KEY_NAME
        if(signer.empty()&&identity::accountIsKey(key))return 403;
#endif
        return 0;};
    auto refusal=[&](int status){return answer(status,status==401?"this server takes signed calls from the launcher (identity keys)":"a call acts only for the player whose key signed it");};
    // Kick and ban (README): a banned player's launcher is refused every call but reading the rules.
    auto barred=[&](const std::string& key)->bool{
#ifndef MUTANT_BAN_API
        return w.banned(key);
#else
        (void)key;return false;
#endif
        };
    if(read){
#ifndef MUTANT_API_KEY
        if(!accountKeyText(player))return answer(400,"player: the account key their game signs in with");
#endif
#ifdef MUTANT_API_FRIENDS_ANY
        if(friends)return ok(w.apiFriends(player));
#endif
        if(int r=actor(player))return refusal(r);
        if(barred(player))return answer(403,"this player is banned from this server");
        return ok(call=="me"?w.apiMe(player):friends?w.apiFriends(player):call=="contracts"?w.apiContracts(player):w.apiMine(player));}
    if(collect){
        // Collections (../docs/COLLECTIONS.md). collection: {"player":KEY,"objects":[ID,...]} or {"player":KEY,"near":METRES},
        // optional "name"; import: {"player":KEY,"collection":TEXT,"place":"here|original"}. Both: optional "relay_id"
        // (decimal) under identity none, where a relay id is whatever the launcher names; under keys it is the key's.
        if(method!="POST")return answer(404,"not found");
        Value in;
        try{if(text.size()>collection::MaxTextChars+1024)bad("too long");in=json::parseBody(text);if(!in.isObject())bad("not an object");}
        catch(const std::exception&){return answer(400,"the body is a JSON object");}
        const std::vector<std::string> fields=call=="collection"?std::vector<std::string>{"player","objects","near","name","relay_id"}:std::vector<std::string>{"player","collection","place","relay_id"};
        for(auto& m:in.members()){
            if(std::find(fields.begin(),fields.end(),m.first)==fields.end())return answer(400,"unknown field "+m.first);
            const bool good=m.first=="objects"?m.second.isArray():m.first=="near"?m.second.isInt():m.second.isString();
            if(!good)return answer(400,m.first+" is in the wrong form");}
        const std::string key=in.get("player").string();
        if(!accountKeyText(key))return answer(400,"player: the account key their game signs in with");
        if(int r=actor(key))return refusal(r);
        if(barred(key))return answer(403,"this player is banned from this server");
        uint64_t relayId=0;
        if(keys){identity::PublicKey k{};if(identity::keyOf(key,k))relayId=identity::relayId(k);}
        else if(in.has("relay_id")){
            const std::string r=in.get("relay_id").string();
            if(r.empty()||r.size()>20||r.find_first_not_of("0123456789")!=std::string::npos)return answer(400,"relay_id: the player number in decimal");
            relayId=std::stoull(r);}
        try{
            if(call=="collection"){
                std::vector<std::string> ids;
                for(auto& i:in.get("objects").items()){if(!i.isString()||!objectIdText(i.string()))return answer(400,"objects: a list of object ids");ids.push_back(i.string());}
                if(in.has("objects")&&ids.empty())return answer(400,"objects: name at least one");
                return ok(w.apiCollection(key,ids,in.get("near").integer(),in.get("name").string(),relayId,now));}
            const bool owner=!signer.empty()&&signer==w.owner();
            return ok(w.apiImport(key,in.get("collection").string(),in.get("place").string(),relayId,owner,now,source));
        }catch(const Refused& e){return answer(e.status,e.what());}
        catch(const std::exception& e){return answer(403,e.what());}}
    if(friends){
        // {"player":KEY,"add":[...],"remove":[...],"show_others":"everyone|friends|nobody|default"}, one or more of the last three.
        std::string why;Value in=body(text,{"player","show_others"},why,{},{"add","remove"});if(!why.empty())return answer(400,why);
        const std::string key=in.get("player").string();
        if(!accountKeyText(key))return answer(400,"player: the account key their game signs in with");
#ifndef MUTANT_API_FRIENDS_ANY
        if(int r=actor(key))return refusal(r);
#endif
        if(barred(key))return answer(403,"this player is banned from this server");
        std::vector<std::string> add,remove;for(auto& i:in.get("add").items())add.push_back(i.string());for(auto& i:in.get("remove").items())remove.push_back(i.string());
        try{w.apiSetFriends(key,add,remove,in.get("show_others").string(),source);}
        catch(const Refused& e){return answer(e.status,e.what());}
        catch(const std::exception& e){std::string m=e.what();return answer(m.find("all its players")!=std::string::npos||m.find("no player of this world")!=std::string::npos||m.find("two players")!=std::string::npos?403:400,m);}
        return ok(w.apiFriends(key));}
    // A change: one JSON object with exactly the fields of this call, all of them checked before anything changes.
    Value in;
    try{if(text.size()>MaxApiBody)bad("too long");in=json::parseBody(text);if(!in.isObject())bad("not an object");}
    catch(const std::exception&){return answer(400,"the body is a JSON object");}
    const std::vector<std::string> fields=call=="choices"?std::vector<std::string>{"player","offer_builds","offer_old"}:
                                          call=="offer"?std::vector<std::string>{"player","object","all","answer"}:call=="ticket"?std::vector<std::string>{"player","name"}:call=="notice-token"?std::vector<std::string>{"player","colour","relay_id","name"}:pass?std::vector<std::string>{"player"}:std::vector<std::string>{"player","object","all"};
    for(auto& m:in.members()){
#ifdef MUTANT_API_CHOICES_MEMBER
        if(m.first=="member")continue;
#endif
        if(std::find(fields.begin(),fields.end(),m.first)==fields.end())return answer(400,"unknown field "+m.first+" (member and the policy are the owner's: openstrand-server player-set, policy, or the owner's calls)");
        if(m.first=="all"?m.second.kind()!=Value::Bool||!m.second.boolean():!m.second.isString())return answer(400,m.first+(m.first=="all"?" is true":" is text"));}
    const std::string key=in.get("player").string();
#ifndef MUTANT_API_KEY
    if(!accountKeyText(key))return answer(400,"player: the account key their game signs in with");
#endif
    if(int r=actor(key))return refusal(r);
    if(barred(key))return answer(403,"this player is banned from this server");
    try{
        if(pass){
            if(call=="ticket")return ok(w.apiTicket(key,now,in.get("name").string(),source));
            identity::PublicKey k{};if(!identity::keyOf(key,k))return answer(403,"a relay token is for a player's key");
            return ok(w.apiRelayToken(key,identity::relayId(k),now,source));}
        if(call=="notice-token"){
            try{colours::preference(in.get("colour").string());}catch(const std::exception& e){return answer(400,e.what());}
            uint64_t relay=0;
            if(w.policy().identity=="keys"){identity::PublicKey pub{};if(!identity::keyOf(key,pub))return answer(403,"a player key is required");relay=identity::relayId(pub);}
            else if(in.has("relay_id")){
                const auto id=in.get("relay_id").string();if(id.empty()||id.size()>20)return answer(400,"bad relay id");
                for(char c:id){if(c<'0'||c>'9'||relay>(UINT64_MAX-uint64_t(c-'0'))/10)return answer(400,"bad relay id");relay=relay*10+uint64_t(c-'0');}
                if(!relay)return answer(400,"bad relay id");
            }
            return ok(w.apiNoticeToken(key,now,in.get("colour").string(),relay,source,in.get("name").string()));
        }
        if(call=="choices"){
            w.apiChoices(key,in.get("offer_builds").string(),in.get("offer_old").string(),source);
#ifdef MUTANT_API_CHOICES_MEMBER
            if(in.has("member"))w.setPlayer(playerId(key),"member="+in.get("member").string());
#endif
            return ok(w.apiMe(key));}
        const std::string object=in.get("object").string();const bool all=in.get("all").boolean();
#ifndef MUTANT_API_ALL_IMPLIED
        if(all==!object.empty())return answer(400,"name one object, or all");   // a body that names nothing changes nothing
#endif
        Value out=Value::object();
        if(call=="offer"){
            const std::string a=in.get("answer").string();
            if(!oneOf(a,{"","yes","no"}))return answer(400,"answer is yes or no");
            out.set(a=="no"?"kept":"offered",int64_t(w.offer(playerId(key),object,a!="no")));}
        else{auto r=w.withdraw(playerId(key),object);out.set("remnants",int64_t(r.remnants));out.set("removed",int64_t(r.removed));}
        out.set("me",w.apiMe(key));return ok(out);
    }catch(const Refused& e){return answer(e.status,e.what());}
    catch(const std::exception& e){return answer(403,e.what());}
}
// Vehicles left for the others (world.h vehicleSay, vehicleRead; README "Vehicles left for the others"), under the rule
// `cargo`: what a player leaves in the world lies there for the others until someone takes it.
void World::parkedPrune(int64_t now){
    // A vehicle nobody took in a week goes.
    for(auto it=parked_.begin();it!=parked_.end();){
#ifndef MUTANT_VEHICLES_FOREVER
        if(now-it->second.placed>VehicleKeepSeconds){parkedGoneId(it->first);it=parked_.erase(it);dirty_=true;continue;}
#endif
        ++it;}
}
Reply World::vehicleSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
#ifndef MUTANT_VEHICLES_OFF
    if(policy_.cargo!="on")return refuse(403,"vehicles-off","vehicles are not shared on this server");
#endif
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"vehicles","not JSON");}
    const std::string op=d.get("op").string();
    parkedPrune(now);
    if(op=="take"||op=="back"){
        auto found=parked_.find(d.get("id").string());
        if(found==parked_.end())return refuse(409,"vehicle-gone","someone took it first, or it is gone");
        const bool own=found->second.owner==me->id;
#ifndef MUTANT_VEHICLES_BACK_ANYONE
        if(op=="back"&&!own)return refuse(403,"vehicle-not-yours","only its owner drives it back");
#endif
#ifndef MUTANT_VEHICLES_TAKE_OWN
        if(op=="take"&&own)return refuse(409,"vehicle-own","it is yours: drive it back instead");
#endif
        note("vehicle "+found->first+(op=="take"?" taken by ":" driven again by its owner ")+me->name);
        parkedGoneId(found->first);parked_.erase(found);dirty_=true;++changes_;
        Value out=Value::object();out.set("format",1);return ok(out);}
    if(op!="park")return refuse(400,"vehicles","op is park, take or back");
    auto finite=[&](const Value& v,double& out,double limit){if(v.isInt()||v.kind()==json::Value::Real)out=v.real();else return false;return std::isfinite(out)&&std::fabs(out)<limit;};
    Parked p;p.owner=me->id;p.placed=now;
    p.kind=d.get("kind").integer();p.variant=d.get("variant").integer();p.paint=d.get("paint").integer();
    if((p.kind!=1&&p.kind!=2)||p.variant<0||p.variant>63||p.paint<0||p.paint>0xfff)return refuse(400,"vehicles","kind 1 (bike) or 2 (truck), variant 0..63, paint 0..4095");
    if(!finite(d.get("x"),p.x,1e7)||!finite(d.get("y"),p.y,1e7)||!finite(d.get("z"),p.z,1e7))return refuse(400,"vehicles","a place (x, y, z) is needed");
    const auto& rot=d.get("rot").items();
    bool rotOk=rot.size()==9;for(size_t i=0;rotOk&&i<9;++i)rotOk=finite(rot[i],p.rot[i],1.01);
    if(!rotOk)return refuse(400,"vehicles","rot: the nine numbers of a rotation, row by row");
    p.area=std::clamp<int64_t>(d.get("area").integer(),0,65535);
    const int64_t pid=d.get("pid").integer();p.pid=pid>0&&pid<=999999999999999?uint64_t(pid):0;
#ifndef MUTANT_VEHICLES_UNLIMITED
    // His oldest goes past VehiclesPerPlayer (a vehicle left the day before is not driven again by this game), the world's
    // oldest past VehiclesMax.
    auto oldestOf=[&](bool his){auto best=parked_.end();
        for(auto it=parked_.begin();it!=parked_.end();++it){if(his&&it->second.owner!=me->id)continue;
            if(best==parked_.end()||it->second.placed<best->second.placed||(it->second.placed==best->second.placed&&it->first<best->first))best=it;}
        return best;};
    size_t mine=0;for(auto& k:parked_)if(k.second.owner==me->id)++mine;
    if(mine>=VehiclesPerPlayer){auto o=oldestOf(true);parkedGoneId(o->first);parked_.erase(o);}
    if(parked_.size()>=VehiclesMax){auto o=oldestOf(false);parkedGoneId(o->first);parked_.erase(o);}
#endif
    p.id=freshId("y",me->id);p.stamp=++stamps_;parked_[p.id]=p;dirty_=true;++changes_;
    note("vehicle "+p.id+" left by "+me->name);
    Value out=Value::object();out.set("format",1);out.set("id",p.id);return ok(out);
}
Reply World::vehicleRead(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_VEHICLES_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    parkedPrune(now);
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_&&n>=parkedFloor_){after=n;full=false;}}
    Value list=Value::array(),removed=Value::array();bool more=false;
    const bool on=policy_.cargo=="on";
    for(auto& k:parked_){
        const Parked& p=k.second;
        if(!on)break;
#ifndef MUTANT_VEHICLES_OWN
        if(p.owner==myId)continue;   // his game has it
#endif
        if(!full&&p.stamp<=after)continue;
        if(list.items().size()>=BuiltFullMax){more=true;continue;}
        Value v=Value::object();v.set("id",p.id);v.set("kind",p.kind);v.set("variant",p.variant);v.set("paint",p.paint);
        v.set("x",p.x);v.set("y",p.y);v.set("z",p.z);Value r=Value::array();for(double x:p.rot)r.push(x);v.set("rot",r);v.set("area",p.area);v.set("pid",int64_t(p.pid));
        list.push(v);}
    if(!full)for(auto& d:parkedGone_)if(d.second>after)removed.push(d.first);
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("wait_ms",timers().vehicleWaitMs);out.set("vehicles",list);out.set("removed",removed);out.set("more",more);
    return ok(out);
}
}
namespace world {
// Cargo handed from one player to another (handover.h): the World identifies the player by his notice token and finds
// his relay id (under identity keys its own record, made from his key; otherwise what his game says), the Store decides.
handover::Who World::handoverWho(const std::string& token,const Player& p,const std::string& relay) const {
    handover::Who who;who.id=p.id;who.name=p.name;
    if(policy_.identity=="keys"){auto t=noticeTokens_.find(token);if(t!=noticeTokens_.end())who.relay=relayIdOf(t->second.account);}
    else{uint64_t r=0;if(handover::unhex(relay,r))who.relay=r;}
    return who;
}
Reply World::handoverSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"handover","not JSON");}
#ifndef MUTANT_HANDOVER_OFF
    // A hand-over already under way finishes when the rule changes; a new one needs the rule.
    // A load onto another player's vehicle (`dest`) is cargo too.
    if(policy_.cargo!="on"&&(d.get("op").string()=="offer"||d.get("op").string()=="accept")
#ifdef MUTANT_LOAD_OFF
       &&d.get("dest").string().empty()
#endif
      )return refuse(403,"cargo-off","cargo is not shared on this server");
#endif
    const std::string myId=me->id;const uint64_t before=handovers_.changes();
    auto a=handovers_.say(handoverWho(token,*me,d.get("me").string()),d,now,[&]{return freshId("h",myId);});
    if(handovers_.changes()!=before)dirty_=true;
    if(a.status!=200){
        if(a.status!=409)note("handover refused for "+me->name+": "+a.message+" ("+a.code+")");
        Value e=a.body;e.set("status",std::to_string(a.status));e.set("code",a.status);e.set("message",a.message+" ("+a.code+")");return Reply{a.status,e.dump()};}
    const std::string op=d.get("op").string();
    if(op!="offer"||a.body.get("state").string()=="open")note("handover "+a.body.get("id").string()+" "+op+" by "+me->name);
    return ok(a.body);
}
Reply World::handoverRead(const std::string& token,const std::string& relay,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_HANDOVER_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    handover::Who who;if(me)who=handoverWho(token,*me,relay);
    const uint64_t before=handovers_.changes();
    Value out=handovers_.read(who,now,policy_.cargo=="on",timers().handoverWaitLiveMs,timers().handoverWaitIdleMs);
    if(handovers_.changes()!=before)dirty_=true;
    return ok(out);
}
}

namespace world {
Reply World::statsRead(const std::string& token,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
#ifndef MUTANT_STATS_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    std::vector<stats::Player> players;
    for(auto& p:players_)if(!p.second.banned&&(policy_.stats=="everyone"||(me&&p.second.id==me->id)))players.push_back({p.second.id,p.second.name,p.second.stats.values});
    return Reply{200,stats::leaderboard(players,me?me->id:std::string(),policy_.stats=="everyone").dump()};
}
bool World::delivered(const std::string& account){
    std::lock_guard<std::mutex> g(lock_);const auto p=players_.find(account);if(p==players_.end())return false;
    p->second.stats.add(stats::Deliveries);dirty_=true;++changes_;return true;}
std::map<std::string,PorterFacts> World::porterFacts(int64_t now) const {
    std::lock_guard<std::mutex> g(lock_);std::map<std::string,PorterFacts> out;
    for(const auto& [key,p]:players_){if(p.banned)continue;
        PorterFacts f;f.name=p.name;f.id=policy_.identity=="keys"?relayIdOf(p.key):p.relayId;
        const auto at=f.id?spots_.find(f.id):spots_.end();f.here=at!=spots_.end()&&now-at->second.at<=60;
        const auto& v=p.stats.values;using namespace porterlevel;constexpr int64_t Km=100000;   // the distances are counted in centimetres
        f.deeds[Deliveries]=v[stats::Deliveries];f.deeds[Built]=v[stats::Structures];f.deeds[Raised]=v[stats::Level1]+v[stats::Level2]+v[stats::Level3];
        f.deeds[Walked]=v[stats::Walked]/Km;f.deeds[Driven]=v[stats::Driven]/Km;f.deeds[Likes]=v[stats::LikesReceived];f.deeds[Mules]=v[stats::Mules];
        out.emplace(key,std::move(f));}
    return out;
}
Reply World::rankingsRead(const std::string& token,bool all,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    Value out=Value::object();out.set("on",policy_.rankings=="on");out.set("others",policy_.stats=="everyone");
    const Rankings::Counts counts=[this](const std::string& p){return ranked(p);};
    const bool names=policy_.stats=="everyone";
    out.set("boards",policy_.rankings=="on"?rankings_.boards(me->id,names,all&&names,10,counts,[this](const std::string& id){const Player* p=playerById(id);return p?p->name:std::string();}):Value::array());
    return Reply{200,out.dump()};
}
}

namespace world {
World::Player* World::relayPlayer(uint64_t relayId){
    if(!relayId)return nullptr;
    const bool keys=policy_.identity=="keys";
    auto idOf=[&](const Player& p){return keys?relayIdOf(p.key):p.relayId;};
    auto build=[&]{
        byRelay_.clear();
        for(auto& kv:players_){const uint64_t id=idOf(kv.second);if(id&&!kv.second.banned)byRelay_.emplace(id,kv.first);}
        byRelaySize_=players_.size();byRelayKeys_=keys;byRelayStale_=false;};
    if(byRelayStale_||byRelaySize_!=players_.size()||byRelayKeys_!=keys)build();
    for(int pass=0;pass<2;++pass){
        auto i=byRelay_.find(relayId);if(i==byRelay_.end())return nullptr;
        auto p=players_.find(i->second);
        if(p!=players_.end()&&idOf(p->second)==relayId&&!p->second.banned)return &p->second;
        build();}   // that player's relay id or ban changed since: once more from the players as they are
    return nullptr;}
const std::string* World::accountOf(uint64_t relayId) const {
    if(travelIndexSize_!=players_.size()){
        travelAccounts_.clear();for(auto& p:players_)if(identity::accountIsKey(p.first))travelAccounts_[relayIdOf(p.first)]=p.first;
        travelIndexSize_=players_.size();}
    const auto account=travelAccounts_.find(relayId);return account==travelAccounts_.end()?nullptr:&account->second;}
World::Player* World::statsPlayer(uint64_t relayId){
    // Only player keys bind a relay id to an account. Never infer identity from a display name.
    if(policy_.identity!="keys")return nullptr;
    const auto* account=accountOf(relayId);if(!account)return nullptr;
    auto player=players_.find(*account);if(player==players_.end()||player->second.banned)return nullptr;
    return &player->second;
}
cases::Place World::casePlace(const std::string& holder,const std::string& where,const std::string& carrier,int64_t now) const {
    const Player* p=playerById(holder);if(!p||p->banned)return {};
    if(where=="vehicle"){
        auto v=parked_.find(carrier);if(v==parked_.end()||v->second.owner!=holder)return {};
        const auto& c=v->second;return cases::Place{c.x,c.y,c.z,0,c.area,now,true};}
    auto pos=casePlaces_.find(holder);if(pos==casePlaces_.end())return {};
    return pos->second;
}
// A case names its holder by account; a game shows people by name: every case in an answer gets `holder_name` too.
static void nameHolders(Value& v,const std::function<std::string(const std::string&)>& nameOf){
    if(v.isArray()){Value out=Value::array();for(auto x:v.items()){nameHolders(x,nameOf);out.push(std::move(x));}v=std::move(out);return;}
    if(!v.isObject())return;
    if(!v.get("holder").string().empty()){auto n=nameOf(v.get("holder").string());if(!n.empty())v.set("holder_name",n);}
    for(const char* k:{"case","cases","answers"})if(v.has(k)){Value c=v.get(k);nameHolders(c,nameOf);v.set(k,std::move(c));}
}
size_t World::resetWorldCargo(int64_t area){std::lock_guard<std::mutex> g(lock_);const auto n=cases_.unretire(area);if(n){dirty_=true;++changes_;}return n;}
// What the server's world_cargo rule covers: map items (w), generated items (g) and MULE loot (m); a story or ledger case (u, c) is not.
static bool worldCaseId(const std::string& id){return !id.empty()&&(id[0]=='w'||id[0]=='g'
#ifndef MUTANT_CASES_MULE_RULE
    ||id[0]=='m'
#endif
    );}
Reply World::casesSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    if(policy_.cargo!="on")return refuse(403,"cargo-off","cargo is not shared on this server");
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"cases","not JSON");}
    const auto id=d.get("id").string();
#ifndef MUTANT_CASES_MAP_RULE
    if(policy_.worldCargo!="on"&&worldCaseId(id))return refuse(403,"world-cargo-off","world cargo is not shared on this server");
#endif
    // A give names its receiver by account, which a game does not know of another player: `to_relay` (his relay id, 16 hex
    // digits, as the games see each other) is resolved here the way the relay's places are (noteTravel). Never by name.
    if(d.isObject()&&d.get("op").string()=="give"&&d.has("to_relay")){
        uint64_t relayId=0;std::string account;
        if(d.get("to_relay").isString()&&handover::unhex(d.get("to_relay").string(),relayId)&&relayId)
            if(const Player* player=relayPlayer(relayId))account=player->id;
        if(account.empty())return refuse(404,"cases","no player with that relay id");
        d.set("to",account);}
#ifndef MUTANT_CASES_JOINER_RULE
    {cases::Store::Joiner j;j.mode=policy_.joinerCargo;j.fallback=policy_.joinerCargoFallback;j.gear=policy_.joinerCargoGear;j.timeout=policy_.joinerCargoTimeout;cases_.joiner(j);}
#endif
    const auto liveWorldBefore=cases_.liveWorld();
    const auto* lying=d.isObject()?cases_.find(d.get("id").string()):nullptr;const bool again=lying&&lying->where=="ground";   // its place said again: not another set-down
    cases_.book=std::to_string(common::fnv1a64("cases:"+serverId_));   // the same as long as the world is
    cases_.returned=[this](const std::string& who,const std::string& id){return journal_.again(who,id);};
    auto before=cases_.version();auto a=cases_.say(me->id,d,now,[&](const auto& holder,const auto& where,const auto& carrier){return casePlace(holder,where,carrier,now);},policy_.caseAbsentSeconds,policy_.muleRestockMinutes);
    if(cases_.version()!=before){dirty_=true;++changes_;}
    journalTake(now);
    if(liveWorldBefore<=20000&&cases_.liveWorld()>20000)note("world cargo: more than 20000 live cases");
    for(const auto& w:cases_.takeWarnings())note(w);
    // The cargo statistics count what a porter set down in the world and what he took from it.
    if(a.status==200&&d.isObject()){const std::string op=d.get("op").string();
        if(op=="put"&&d.get("where").string()=="ground"&&!again)players_.at(me->key).stats.add(stats::CargoPlaced);
        else if(op=="take")players_.at(me->key).stats.add(stats::CargoTaken);}
#ifndef MUTANT_CASES_NO_HOLDER_NAME
    nameHolders(a.body,[&](const std::string& id){for(const auto& kv:players_)if(kv.second.id==id)return kv.second.name;return std::string();});
#endif
    return Reply{a.status,a.body.dump()};
}
Reply World::casesRead(const std::string& token,const std::string& since,const std::string& area,const std::string& x,const std::string& z,const std::string& radius,const std::string& run,const std::string& start,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    if(policy_.cargo!="on")return refuse(403,"cargo-off","cargo is not shared on this server");
    uint64_t version=0;int64_t a=0;double px=0,pz=0,r=1500;
    auto wholeNumber=[](const std::string& s,int64_t& n){n=0;if(s.empty())return false;for(char c:s){if(c<'0'||c>'9'||n>(INT64_MAX-(c-'0'))/10)return false;n=n*10+c-'0';}return true;};
    auto real=[](const std::string& s,double& n){if(s.empty())return false;char* end=nullptr;n=std::strtod(s.c_str(),&end);return end==s.c_str()+s.size()&&std::isfinite(n)&&std::fabs(n)<=1e7;};
    if(!wholeNumber(area,a)||a<0||a>65535||!real(x,px)||!real(z,pz)||(!radius.empty()&&(!real(radius,r)||r<0)))return refuse(400,"cases","area, x, z and a nonnegative radius are needed");
    if(!since.empty()){
        int64_t v=0;if(!wholeNumber(since,v)||v<0)return refuse(400,"cases","since is a version number");version=uint64_t(v);}
    int64_t in=0,began=0;if(!run.empty()&&(!wholeNumber(run,in)||in>0xffffffffll))return refuse(400,"cases","job is the number of a run");
    if(!start.empty()&&!wholeNumber(start,began))return refuse(400,"cases","start is when a run began");
    const auto before=cases_.version();
#ifndef MUTANT_CASES_JOB_NOT_SAID
    if(!run.empty())cases_.playing(me->id,uint32_t(in),began,now);
#endif
    auto out=cases_.read(me->id,version,a,px,pz,r,now,[&](const auto& holder,const auto& where,const auto& carrier){return casePlace(holder,where,carrier,now);},policy_.caseAbsentSeconds);
    if(in){out.set("job",in);out.set("made",cases_.madeOf(uint32_t(in)));}
    journalTake(now);
    if(cases_.version()!=before){dirty_=true;++changes_;}
    out.set("world_on",policy_.worldCargo=="on");out.set("server",serverId_);
    if(policy_.worldCargo!="on"){auto list=Value::array();for(auto& c:out.get("cases").items()){const auto id=c.get("id").string();if(!worldCaseId(id))list.push(c);}out.set("cases",list);out.set("retired",Value::array());out.set("world_set",Value::array());out.set("mules",Value::array());}
    nameHolders(out,[&](const std::string& id){for(const auto& kv:players_)if(kv.second.id==id)return kv.second.name;return std::string();});
    return ok(out);
}
void World::journalTake(int64_t now){
    for(auto& h:cases_.takeHappened()){journal::Line l;l.kind=h.kind;l.by=h.by;l.byName=h.by.empty()?std::string():nameOf(h.by);l.whom=h.whom;l.hash=h.thing.hash;l.mission=h.mission;l.kept=h.kept;l.made=h.made;l.waiting=h.waiting;
        if(h.kind=="gone"||h.kind=="lost"){l.things.push_back(h.thing);l.cases.push_back(h.id);}
        journal_.note(std::move(l),now);dirty_=true;}}
void World::journalStory(const std::string& kind,const std::string& by,const std::string& name,const std::vector<int64_t>& orders,int64_t now){
    std::lock_guard<std::mutex> g(lock_);journal::Line l;l.kind=kind;const auto who=players_.find(by);l.by=who==players_.end()?by:who->second.id;l.byName=name;l.whom=journal::Everybody;l.orders=orders;if(l.orders.size()>journal::OrdersMax)l.orders.erase(l.orders.begin(),l.orders.end()-long(journal::OrdersMax));
    journal_.note(std::move(l),now);dirty_=true;++changes_;}
Reply World::journalRead(const std::string& token,const std::string& version,bool where,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    journalTake(now);
    if(journal_.meet(me->id)){dirty_=true;++changes_;}
    const auto waiting=cases_.waiting(me->id,now);
    // What waits changes without a line of its own when the game confirms it: both are in the number.
    const auto mark=std::to_string(journal_.version())+"-"+std::to_string(cases_.stashStamp(me->id))+"-"+std::to_string(journal_.seen(me->id))+(where?"-"+std::to_string(cases_.version()):std::string());
    Value out=Value::object();out.set("format",1);out.set("version",mark);
#ifndef MUTANT_JOURNAL_ALWAYS_WHOLE
    if(version==mark){out.set("unchanged",true);return ok(out);}
#endif
    auto lines=Value::array();
    for(const auto* l:journal_.of(me->id)){auto e=Value::object();e.set("id",l->id);e.set("ago",std::max<int64_t>(0,now-l->at));e.set("kind",l->kind);e.set("mine",l->by==me->id);e.set("everybody",l->whom==journal::Everybody);
        // Whose thing it was, when he did something to another's.
        auto by=nameOf(l->by);if(by.empty())by=l->byName;
        e.set("by",by);if(l->whom!=me->id&&l->whom!=journal::Everybody)e.set("whom",nameOf(l->whom));
        if(l->hash)e.set("hash",l->hash);
        e.set("count",l->count);if(l->mission)e.set("order",l->mission);
        if(l->kind=="gear"){e.set("kept",l->kept);e.set("made",l->made);e.set("waiting",l->waiting);}
        if(!l->orders.empty()){auto o=Value::array();for(auto n:l->orders)o.push(n);e.set("orders",o);}
        if(l->undone)e.set("undone",true);
        if(policy_.cargoUndo=="on"&&policy_.cargo=="on"&&journal::Book::canUndo(*l,me->id,now))e.set("undo",uint64_t(l->things.size()));
        lines.push(e);}
    out.set("lines",lines);out.set("seen",journal_.seen(me->id));out.set("waiting",waiting);out.set("fetched",cases_.fetched(me->id));
    if(where){auto list=Value::array();if(policy_.cargo=="on")for(const auto* c:cases_.elsewhere(me->id)){auto e=Value::object();e.set("id",c->id);e.set("hash",c->hash);e.set("amount",c->amount);e.set("where",c->where);
            if(!c->holder.empty()&&c->where!="mule"&&c->where!="post")e.set("who",nameOf(c->holder));
            else{e.set("x",c->at.x);e.set("y",c->at.y);e.set("z",c->at.z);e.set("area",c->at.area);}
            if(c->unit>=0){e.set("order",c->mission);e.set("unit",c->unit);}
            list.push(e);}
        out.set("elsewhere",list);}
    return ok(out);}
Reply World::journalSay(const std::string& token,const std::string& body,int64_t now){
    std::lock_guard<std::mutex> g(lock_);auto* me=chatPlayer(token,now);
    if(!me)return noticeTokenRefused();
    Value d;try{d=json::parseBody(body);}catch(const std::exception&){return refuse(400,"journal","not JSON");}
    const auto op=d.get("op").string();const auto id=d.get("id").integer(-1);
    if((op!="seen"&&op!="undo")||id<0)return refuse(400,"journal","op is seen or undo, with a line's id");
    Value out=Value::object();out.set("format",1);
    if(op=="seen"){if(journal_.read(me->id,uint64_t(id))){dirty_=true;++changes_;}out.set("seen",journal_.seen(me->id));return ok(out);}
#ifndef MUTANT_JOURNAL_UNDO_RULE
    if(policy_.cargoUndo!="on"||policy_.cargo!="on")return refuse(403,"cargo-undo-off","used and lost cargo is not given back on this server");
#endif
    auto* l=journal_.find(uint64_t(id));
    if(!l||!journal::Book::canUndo(*l,me->id,now))return refuse(409,"not-undoable","that cannot be taken back");
    std::vector<journal::Thing> back;
    for(size_t i=0;i<l->things.size();++i){
#ifndef MUTANT_JOURNAL_UNDO_FOUND
        // A lost case lies somewhere until somebody finds it: found, it is not given back as well.
        if(l->kind=="lost"&&!cases_.foundAgain(l->cases[i],now))continue;
#endif
        back.push_back(l->things[i]);}
    if(back.empty()){journal_.changed(*l);dirty_=true;return refuse(409,"found","somebody has found it already");}
    const auto n=back.size();if(cases_.wait(me->id,std::move(back),"undo-"+std::to_string(l->id),"undo",now).empty())return refuse(507,"full","the server has no room to keep it for you");
    journal_.changed(*l);dirty_=true;++changes_;out.set("waiting",uint64_t(n));return ok(out);}
void World::noteTravel(uint64_t relayId,uint32_t area,const std::array<double,3>& position,uint16_t flags,uint64_t ms,int64_t seconds){
    std::lock_guard<std::mutex> g(lock_);
    if(seconds>0){
        if(const Player* player=relayPlayer(relayId))casePlaces_[player->id]=cases::Place{position[0],position[1],position[2],0,int64_t(area),seconds,true};
        // The cases' upkeep counts in seconds: once a second is enough, however many samples the relay hands on.
        if(seconds!=maintainedAt_){maintainedAt_=seconds;
         const auto before=cases_.version();cases_.maintain(seconds,policy_.caseAbsentSeconds,[&](const auto& holder,const auto& where,const auto& carrier){return casePlace(holder,where,carrier,seconds);});
         if(cases_.version()!=before)dirty_=true;
         journalTake(seconds);}
    }
    auto* p=statsPlayer(relayId);if(!p)return;
    const auto before=p->stats.values;stats::travel(p->stats,p->travel,stats::Place{position,ms,area,flags,true});
    if(before!=p->stats.values)dirty_=true;
}
void World::noteLike(uint64_t from,uint64_t to,uint32_t serial){
    std::lock_guard<std::mutex> g(lock_);if(from==to)return;
    auto* giver=statsPlayer(from);auto* receiver=statsPlayer(to);if(!giver||!receiver)return;
    if(!giver->stats.once("like:"+std::to_string(to)+":"+std::to_string(serial),1))return;
    giver->stats.add(stats::LikesGiven);receiver->stats.add(stats::LikesReceived);dirty_=true;
}
}
